# Ludex DX12 Latency Layer (sperimentale)

Strato di compatibilità e controllo latenza per DirectX 12: un proxy `dxgi.dll` (il layer vero e
proprio) e un proxy `d3d12.dll` opzionale (solo pass-through), da copiare accanto all'eseguibile
del gioco. Tutti gli export vengono inoltrati alle DLL di sistema (`System32\dxgi.dll` e
`System32\d3d12.dll`); il layer aggiunge solo hook mirati al percorso di presentazione (swapchain).
Il gioco continua a usare il runtime e i driver reali, quindi le interfacce COM, il DRM e il resto
dell'API restano quelli nativi.

> Stato: sperimentale. Build e hook sono verificati con un test headless e con **Persona 3 Reload**
> (vedi sotto). Per Persona 3 Reload serve **solo `dxgi.dll`**: una `d3d12.dll` locale, anche
> quella originale di Windows, blocca l'avvio DX12 del gioco.

## Cosa fa

| Modulo | Contenuto |
| --- | --- |
| `dxgi.dll` | **Richiesto.** 19 export su 19 inoltrati. `CreateDXGIFactory`, `CreateDXGIFactory1` e `CreateDXGIFactory2` vengono agganciati: la factory restituita viene agganciata su `CreateSwapChain`, `CreateSwapChainForHwnd` e `CreateSwapChainForComposition`; lo swapchain creato viene agganciato su `Present` e `Present1`. |
| `d3d12.dll` | **Opzionale.** 18 export su 18 inoltrati 1:1 al runtime di sistema. Non serve al layer: gli hook stanno tutti in `dxgi.dll`. Usalo solo con giochi che accettano una `d3d12.dll` locale. **Non usarlo con Persona 3 Reload**: con qualsiasi `d3d12.dll` accanto a `P3R.exe` il gioco mostra "DX12 is not supported on your system". |

Dopo l'aggancio, prima di ogni `Present` / `Present1`:

1. **Limite frame in volo** (`max_frames_in_flight`): una fence D3D12 dedicata viene creata sul
   device della coda passata allo swapchain. A ogni frame la fence viene segnalata e si attende che
   il frame più vecchio oltre il limite sia completato dalla GPU. Con `1` il frame viene finito di
   renderizzare prima della `Present` (latenza minima); con `2` resta un frame di sovrapposizione
   CPU/GPU. Dopo `fence_timeout_ms` il layer logga una volta e prosegue senza attendere: il gioco
   non si blocca.
2. **Frame limiter** (`fps_cap`): pacing sul tempo di `Present` con timer ad alta risoluzione
   (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`) e spin finale di `spin_us` microsecondi. Serve a
   rendere più stabili i tempi frame (1% lows). Dopo uno stallo lungo il limiter si riallinea invece
   di emettere raffiche di frame.
3. **Override di VSync** (`present_sync_interval`) e **tearing** (`force_tearing`).
4. **Clamp della frame latency DXGI** (`clamp_swapchain_latency`): se il gioco chiama
   `SetMaximumFrameLatency(N)` con N > 1, il layer passa 1. Riduce la coda lato CPU.
5. **Statistiche dei tempi frame** (`stats_interval_s`, `hitch_ms`): ogni N secondi il log
   riporta `avg`, `sd` (deviazione standard), `p99`, `p99.9`, `max` e il numero di frame oltre
   la soglia (`hitch>Xms=...`). Con `hitch_ms=0` la soglia è automatica e si basa sul **periodo
   reale misurato**: 1,5 volte la media esponenziale degli intervalli tra `Present` (es. 25 ms a
   60 FPS, 12,5 ms a 120 FPS). I frame fuori misura non spostano la media, quindi un picco non
   nasconde il successivo. Prima di qualsiasi misura la soglia è 25 ms. Con `hitch_ms>0` vale il
   valore esplicito. Le statistiche funzionano anche con il pacing spento: sono lo strumento per
   misurare prima/dopo dentro il gioco.
6. **Cap automatico dal refresh** (`auto_fps_cap`, `auto_fps_cap_margin`): se `fps_cap=0`, alla
   creazione dello swapchain il layer legge il refresh del monitor collegato e usa
   `refresh - margin` (default 3). Se il refresh non si legge, il cap automatico resta spento.
7. **Spin adattivo** (`adaptive_spin`, `spin_max_us`): se una attesa si sveglia in ritardo di
   oltre 0,3 ms, la parte di spin cresce di 100 us; se i risvegli sono puntuali cala di 25 us
   fino a `spin_us`. Lo spin cresciuto ha un tetto: `min(spin_max_us, 5% del periodo reale del
   frame)`, mai sotto `spin_us`. Default `spin_max_us=500`. Così a 120 FPS lo spin non supera
   ~416 us e a 60 FPS non supera 500 us: il timer dorme il meno possibile senza bruciare CPU
   quando il frame rate è alto.
8. **Percentili nel log**: `p99` e `p99.9` sono calcolati da un istogramma da 0,25 ms; danno i
   "1% lows" in forma di coda dei tempi frame.
9. **Boost del thread di present** (`boost_present_thread`): al primo Present il thread chiamante
   passa a `THREAD_PRIORITY_HIGHEST`. Spento di default.
10. **Cache TLS nel percorso caldo**: la ricerca dell'oggetto agganciato a ogni Present usa una
    cache per thread, quindi mutex e mappa si toccano solo il primo frame.

### Come sono fatti gli hook

Per ogni oggetto agganciato viene copiata la vtable in memoria privata (256 slot) e si sostituisce
solo il puntatore a vtable dentro l'oggetto. L'oggetto COM resta lo stesso: `QueryInterface`,
`AddRef`/`Release` e le interfacce derivate (`IDXGIFactory7`, `IDXGISwapChain4`, ...) non vengono
toccate. La copia deve includere anche gli slot privati oltre l'interfaccia pubblica: il `Release`
interno di DXGI chiama uno slot a offset `0x100` (slot 32). Con una copia di soli 32 slot si ottiene
un crash; con 256 slot no. Gli indici usati sono verificati su Windows SDK 10.0.26100:

| Interfaccia | Slot | Metodo |
| --- | --- | --- |
| `IDXGIFactory` | 10 | `CreateSwapChain` |
| `IDXGIFactory2` | 15 | `CreateSwapChainForHwnd` |
| `IDXGIFactory2` | 24 | `CreateSwapChainForComposition` |
| `IDXGISwapChain` | 8 | `Present` |
| `IDXGISwapChain1` | 22 | `Present1` |
| `IDXGISwapChain2` | 31 | `SetMaximumFrameLatency` |

## Verificato e non verificato

Verificato su questo PC (RTX 5070 Ti, Windows 11, Windows SDK 10.0.26100) con il test headless
`dx12_proxy_smoke`:

- build Release di entrambe le DLL;
- caricamento dei proxy e presenza degli export;
- `D3D12CreateDevice` attraverso il proxy `d3d12.dll`;
- `CreateDXGIFactory2` attraverso il proxy `dxgi.dll` e creazione di uno swapchain nascosto;
- log con `factory hooked`, `swapchain hooked`, `pacing ready`;
- 30 intervalli di `Present` con `fps_cap=60`: **498,9 ms** (atteso ~500 ms);
- `Present1` funzionante attraverso l'hook;
- riga di statistiche nel log con `fps_cap=60`: tre esecuzioni consecutive hanno dato
  `avg=16.67ms sd=0.25-0.26ms p99=17.12ms p999=17.12ms max=17.10-17.19ms hitch>25.0ms=0 (0.00%)
  cap=60.0fps spin=325-525us`. Una esecuzione precedente ha avuto 1 hitch isolato da 26.9 ms
  (sd=1.73ms): rumore del sistema durante il test, non un errore del limiter;
- lettura del refresh del monitor alla creazione dello swapchain: il test rileva `display 200.00 Hz`
  (monitor di questo PC);
- spin adattivo attivo durante il test (la finestra di spin cresce da 200 us fino a ~325-550 us
  quando il timer si sveglia in ritardo di ~400-500 us);
- il clamp `SetMaximumFrameLatency` non è verificabile con lo swapchain nascosto del test:
  anche il DXGI reale, senza hook, rifiuta la chiamata con `DXGI_ERROR_INVALID_CALL` su quello
  swapchain. Nel gioco reale la chiamata è valida e viene passata come 1.

Verificato con **Persona 3 Reload** (Unreal Engine 4.27.2, solo D3D12, Denuvo) su questo PC
(display 200 Hz), con il solo proxy `dxgi.dll` nella cartella del gioco. Note complete, log e
screenshot: [`docs/P3R-TEST.md`](docs/P3R-TEST.md).

- il gioco carica la nostra `dxgi.dll` dalla sua cartella; `d3d12.dll` e `D3D12Core.dll` restano
  quelli di Sistema (`C:\Windows\System32`);
- log: 6 factory agganciate, swapchain agganciata, `pacing ready`, `display 200.00 Hz`;
- filmato iniziale e prologo attraversati fino al controllo libero; poi 5 minuti di gioco
  (dormitorio e scuola, 22.307 frame):
  - 60 FPS (limite del gioco): `avg=16.66-16.78ms sd=0.30-0.65ms p99=17.1-19.1ms max=19-22ms`;
  - 120 FPS (scuola): `avg=8.33ms sd=0.23-0.29ms p99=8.6-8.9ms max=10.8-12.0ms`, uno spike 70.8 ms;
  - picchi del gioco: 482 ms al cambio giorno, 100-118 ms al caricamento della scuola, 34 ms;
- **`d3d12.dll` locale e P3R**: con il proxy `d3d12.dll` nella cartella del gioco (anche da solo,
  anche con `enabled=0`) P3R mostra "DX12 is not supported on your system". Lo stesso errore
  compare con una copia autentica di `C:\Windows\System32\d3d12.dll` nella cartella: non è un
  difetto del nostro codice, P3R non accetta una `d3d12.dll` locale. Per questo il proxy
  `d3d12.dll` è opzionale e per P3R si installa con `-DxgiOnly`;
- Denuvo in P3R accetta la `dxgi.dll` locale (contrariamente al dubbio precedente).

Non verificato:

- nessun confronto A/B con `config/ludex-dx12-baseline.ini` in una sessione reale: il test di 5
  minuti è stato fatto solo con il preset attivo;
- nessuna misura di latenza o di 1% lows in combattimento o in Tartarus (serve molto più prologo
  con un profilo nuovo); la riduzione dello stuttering non è misurata e **non è garantita**
  (vedi la sezione Stuttering);
- `D3D12GetInterface(CLSID_D3D12DeviceFactory)` su questo runtime restituisce `E_NOINTERFACE`
  (`0x80004002`) anche nel runtime di sistema: non dipende dal proxy.

Limiti noti:

- se il gioco ottiene la factory DXGI da `IDXGIDevice::GetAdapter()->GetParent()` invece che da
  `CreateDXGIFactory*`, lo swapchain non viene agganciato: nessun danno, ma nessun effetto;
- **giochi che rifiutano una `d3d12.dll` locale** (provato con Persona 3 Reload): installa solo
  `dxgi.dll` con `-DxgiOnly`. Gli hook non hanno bisogno del proxy `d3d12.dll`;
- giochi con Agility SDK locale (`D3D12Core.dll` nella cartella del gioco): il proxy carica il
  runtime di sistema, quindi può esserci un conflitto di versione;
- anti-cheat o DRM che controllano l'integrità dei moduli caricati: non testato oltre a Denuvo
  in P3R, che accetta la `dxgi.dll` locale;
- non usarlo insieme ad altri proxy `dxgi.dll`/`d3d12.dll` (DXVK, SpecialK, wrapper di overlay);
- solo x64.

## Build

Requisiti: Visual Studio 2022 Build Tools (C++ e MASM), Windows SDK, CMake 3.20+.

```bash
cmake -S ludex-dx12 -B ludex-dx12/build -G "Visual Studio 17 2022" -A x64
cmake --build ludex-dx12/build --config Release
ctest --test-dir ludex-dx12/build -C Release --output-on-failure
```

Output in `ludex-dx12/build/bin/`: `d3d12.dll`, `dxgi.dll`, `ludex-dx12.ini`, `dx12_proxy_smoke.exe`.

## Ottimizzazioni extra rispetto a DX12 standard

DirectX 12 non offre controlli su niente di questo: il layer li aggiunge sopra API, DXGI e
scheduler di Windows.

| Ottimizzazione | Config | Effetto |
| --- | --- | --- |
| Cap automatico dal refresh del monitor | `auto_fps_cap=1`, `auto_fps_cap_margin=3` | frame pacing su misura senza scegliere il numero a mano |
| Spin adattivo sui risvegli del timer | `adaptive_spin=1`, `spin_max_us=500` | il timer dorme poco e lo spin copre solo il ritardo reale; tetto a 5% del periodo del frame |
| Limite frame in volo con fence propria | `max_frames_in_flight=1..2` | la CPU non si porta avanti sulla GPU |
| Clamp della frame latency DXGI | `clamp_swapchain_latency=1` | meno present in coda lato CPU |
| Percentili p99/p99.9 nel log | `stats_interval_s=10` | 1% lows misurati dentro il gioco |
| Boost del thread di present | `boost_present_thread=1` | meno prelazione del sistema sul thread che presenta |
| Cache TLS nel percorso caldo | sempre attiva | un solo lock per thread invece di uno per frame |

Il file `config/ludex-dx12.ini` consegnato è il preset "massime ottimizzazioni" (tranne
`boost_present_thread`, spento perché alza la priorità di un thread di gioco: attivalo se serve).

## Stuttering: cosa può togliere, cosa no, come misurare

Il layer agisce solo sul momento della `Present`. Può togliere:

- jitter e raffiche di frame causati da present irregolari (frame limiter + riallineamento);
- stalli causati dalla CPU che si porta avanti di 2-4 frame sulla GPU (limite frame in volo,
  clamp frame latency);
- micro-scatti dovuti a troppe present in coda dopo un picco.

Non può togliere:

- stalli di **compilazione shader / PSO** (Persona 3 Reload con UE 4.27 li ha quando una scena o
  un effetto appare per la prima volta);
- stalli di **caricamento asset o I/O** del disco;
- stalli della logica di gioco o del DRM/anti-cheat.

Per questo nessuno può garantire "-85% stuttering" prima di aver misurato: la percentuale
possibile dipende da quanta parte degli scatti viene dal present e dalla coda. Il layer però
misura da solo i frame oltre soglia (`hitch`), quindi il confronto si fa con i suoi log:

1. Baseline: usa `config/ludex-dx12-baseline.ini` (hook attivi, pacing spento, statistiche
   accese). Copialo nella cartella del gioco come `ludex-dx12.ini`. Gioca la stessa scena per
   2-3 minuti. Il log contiene una riga `config:` con i valori usati: controlla che ci sia
   `max_frames_in_flight=0 fps_cap=0`.
2. Attivo: rimetti `config/ludex-dx12.ini` (preset massime ottimizzazioni). Stessa scena,
   stessa durata. Per un secondo confronto prova `max_frames_in_flight=1`.
3. Somma i valori `hitch>...=` delle righe `stats` dei due log. Riduzione % =
   `(1 - hitch_attivo / hitch_baseline) * 100`. Se resta sopra il 15% degli scatti di partenza,
   la causa è quasi sempre shader, asset o CPU, non il present: il layer non può agire lì.

## Uso con Persona 3 Reload (Steam)

`P3R.exe` si trova in `...\Steam\steamapps\common\P3R\Binaries\Win64`.

```powershell
# da PowerShell, nella cartella ludex-dx12
.\tools\install.ps1 -GameDir "D:\Games\Persona 3 Reload\P3R\Binaries\Win64" -DxgiOnly
```

Con `-DxgiOnly` lo script copia solo `dxgi.dll` e `ludex-dx12.ini` (e rimuove una vecchia copia
del nostro proxy `d3d12.dll`, se presente). **Non omettere `-DxgiOnly` per P3R**: qualunque
`d3d12.dll` nella cartella del gioco blocca l'avvio DX12. Senza `-DxgiOnly` lo script copia anche
il proxy `d3d12.dll`, come per gli altri giochi. Avvia il gioco: il log è in `ludex-dx12.log`
nella stessa cartella. Per disinstallare, elimina `dxgi.dll`, `d3d12.dll` (se copiata),
`ludex-dx12.ini` e `ludex-dx12.log`.

Valori di partenza ragionevoli (poi misura con CapFrameX/PresentMon):

- `fps_cap`: 162 su 165 Hz, 141 su 144 Hz, 117 su 120 Hz, 177 su 180 Hz, 237 su 240 Hz;
- `max_frames_in_flight`: 2, poi prova 1 per la latenza minima;
- `present_sync_interval`: -1 (metti 0 se il gioco ha V-Sync attivo e vuoi isolare l'effetto);
- `clamp_swapchain_latency`: 1; `adaptive_spin`: 1; `auto_fps_cap`: 1;
- `boost_present_thread`: 0 (prova 1 se il PC resta reattivo);
- `stats_interval_s`: 10, `hitch_ms`: 0 (auto);
- `spin_us`: 200.

## Struttura

```text
ludex-dx12/
├── CMakeLists.txt
├── config/
│   ├── ludex-dx12.ini          preset massime ottimizzazioni (copiato accanto alle DLL)
│   └── ludex-dx12-baseline.ini baseline per il confronto prima/dopo
├── docs/
│   ├── P3R-TEST.md             note del test con Persona 3 Reload (19/12/2026)
│   ├── img/                    screenshot del test
│   └── logs/                   log completo del run P3R
├── include/ludex_dx12/         config.h, log.h
├── src/
│   ├── dllmain.cpp, exports.asm, exports.def            proxy d3d12.dll (pass-through)
│   ├── dxgi_main.cpp, dxgi_exports.asm, dxgi_exports.def proxy dxgi.dll
│   ├── dxgi_hooks.cpp          hook a factory/swapchain, fence, frame limiter
│   ├── vtable.cpp/.h           copia privata della vtable per oggetto
│   ├── config.cpp, log.cpp     ini e log
├── tests/smoke.cpp             test headless
└── tools/install.ps1           copia le DLL in una cartella di gioco
```

## Prossimi passi

- misurare in gioco latenza e tempi frame, con e senza il layer (usare le righe `stats`);
- agganciare `GetFrameLatencyWaitableObject` (slot 33) se il clamp crea problemi alle swapchain
  waitable usate da alcuni giochi;
- agganciare la factory ottenuta via `GetParent`;
- supporto Agility SDK (inoltrare al `D3D12Core.dll` locale del gioco);
- cap adattivo basato sul tempo GPU invece che solo sul tempo di present.
