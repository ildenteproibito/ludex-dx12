# Persona 3 Reload: test del layer, 19 dicembre 2026

Note di test, raccolte mentre lavoravo. Non è un report "pulito": ci sono anche i tentativi
andati male, perché sono quelli che hanno portato alle scelte di oggi.

## Macchina e gioco

- CPU/GPU: RTX 5070 Ti, Windows 11, Windows SDK 10.0.26100, MSVC 14.44.
- Monitor: 2560x1440 a 200 Hz.
- Gioco: Persona 3 Reload (Unreal Engine 4.27.2, solo D3D12, Denuvo), copia in
  `D:\Games\Persona 3 Reload\P3R\Binaries\Win64`.
- Profilo nuovo, nessun salvataggio. Il gioco parte da zero, quindi ho dovuto fare New Game.
- Build del layer: Release, cartella `build/bin`.
- Nella cartella del gioco: `dxgi.dll` e `ludex-dx12.ini` (preset attivo). Nessun `d3d12.dll`.

Config usata nel test (preset attivo di `config/ludex-dx12.ini`):

```
enabled=1
max_frames_in_flight=2
fps_cap=0
auto_fps_cap=1
auto_fps_cap_margin=3
adaptive_spin=1
clamp_swapchain_latency=1
present_sync_interval=-1
stats_interval_s=10
hitch_ms=0
```

## La trafila con d3d12.dll

Primo tentativo: ho copiato entrambi i proxy (`d3d12.dll` e `dxgi.dll`) e l'ini. P3R è morto
dopo mezzo secondo. Nel log del layer c'erano solo `dxgi proxy attached` e un `factory hooked`,
poi niente: nessuna swapchain, nessun messaggio d'errore nel Visualizzatore eventi.

Togliendo i due proxy il gioco parte normale, quindi il problema era nei file aggiunti.
Con `enabled=0` (proxy caricati ma hook spenti) il gioco mostra una finestra:

> DX12 is not supported on your system. Try running without the -dx12 or -d3d12 command line argument.

A quel punto ho separato i due pezzi:

| Nella cartella del gioco | Risultato |
| --- | --- |
| `d3d12.dll` + `dxgi.dll`, `enabled=0` | errore DX12 |
| solo `dxgi.dll` | parte e arriva al titolo |
| solo `d3d12.dll` | errore DX12 |
| solo copia autentica di `C:\Windows\System32\d3d12.dll` | errore DX12 |

L'ultima riga è quella che chiarisce tutto: anche la DLL di Windows messa accanto a `P3R.exe`
dà lo stesso errore. Non è codice nostro. Ho confrontato gli export: il proxy `d3d12.dll` ne
espone 18 come il file di sistema, con gli stessi nomi. P3R (o Denuvo, o il delay-load di
`d3d12.dll` dentro l'exe) rifiuta una `d3d12.dll` che non sia quella di System32.

Quindi il proxy `d3d12.dll` non serve a P3R e l'ho lasciato fuori. Gli hook stanno tutti in
`dxgi.dll`, che da sola funziona. `install.ps1` ora ha `-DxgiOnly` per questo caso.

Moduli caricati da P3R durante il test (da `Get-Process P3R`):

```
dxgi.dll       D:\Games\Persona 3 Reload\P3R\Binaries\Win64\dxgi.dll
dxgi.dll       C:\Windows\system32\dxgi.dll
d3d12.dll      C:\Windows\SYSTEM32\d3d12.dll
D3D12Core.dll  C:\Windows\SYSTEM32\D3D12Core.dll
```

Nel log: 6 factory agganciate, `swapchain 00000000340D2FD0: display 200.00 Hz`,
`hooked (queue ...)`, `pacing ready`.

Una cosa strana vista una volta sola: un avvio, il primo con la finestra "This game supports
online features..." davanti, ha agganciato 5 factory ma nessuna swapchain, e il gioco è andato
avanti lo stesso (senza statistiche). Al riavvio successivo aggancio regolare. Non sono
riuscito a riprodurlo; vale la pena guardarlo se ricapita.

## Come si è svolto il test in gioco

Filmato iniziale lasciato scorrere fino in fondo, senza saltarlo: dura quasi 5 minuti. Poi il
prologo: firma del contratto (il nome è venuto fuori strano, pazienza), arrivo al dormitorio,
4/6 Late Night, dialoghi con Yukari e Mitsuru fino a "Life in the dorms starts today...".
Da lì controllo libero nella stanza.

Finestra di misura: dalle 06:56:05 alle 07:01:05, cinque minuti esatti, 31 righe `stats`
(una ogni 10 secondi), 22.307 frame. Dentro ci sono: movimento nella stanza con WASD, il
passaggio alla giornata successiva (4/7 Tue Early Morning), quindi il corridoio della scuola.

![Persona 3 Reload in gioco, corridoio della scuola, 4/7 Tue Early Morning](img/p3r-gameplay-school-4-7.png)

Screenshot catturato con il layer attivo durante il test (in questo frame il gioco non mostra
l'overlay FPS interno; in altre schermate dello stesso pomeriggio appariva `FPS 120 | GPU 28% |
CPU 9%`).

Log completo di quella esecuzione: [`logs/p3r-run-2026-12-19.log`](logs/p3r-run-2026-12-19.log)
(126 righe `stats`, dalle 06:41 alle 07:01).

## Numeri

Periodo 60 FPS (stanza del dormitorio, gran parte del test):

| metrica | valore tipico | picco |
| --- | --- | --- |
| avg | 16.66 - 16.78 ms | 19.09 ms (finestra con caricamento) |
| sd | 0.30 - 0.65 ms | 27.01 ms (cambio giorno) |
| p99 | 17.1 - 19.1 ms | 68.6 ms |
| max | 19 - 22 ms | 482 ms |

Periodo 120 FPS (scuola):

| metrica | valore tipico | picco |
| --- | --- | --- |
| avg | 8.33 ms | 8.38 ms |
| sd | 0.23 - 0.29 ms | 1.88 ms |
| p99 | 8.6 - 8.9 ms | 11.1 ms |
| max | 10.8 - 12.0 ms | 70.8 ms |

Picchi isolati, con l'orario della riga `stats`:

- 06:56:47 e 06:56:57: 106 ms e 91 ms (transizione dormitorio, cambio scena)
- 06:58:27: **482 ms** (passaggio 4/6 -> 4/7, il più grosso)
- 06:59:07: 100 ms; 06:59:27-47: 118, 61, 89 ms (caricamento della scuola e streaming muovendosi)
- 07:00:07: 33.9 ms (ingresso nel dialogo a scuola, il gioco passa a 120 FPS)
- 07:00:47: 70.8 ms (uno spike isolato a 120 FPS)

Lettura dei dati: a 60 FPS il layer tiene i frame entro ~1 ms dalla media (sd 0.3-0.65 ms,
p99 17-19 ms) finché il gioco non carica qualcosa. I picchi grossi coincidono tutti con
cambi di scena o caricamenti, non con il present, e infatti cadono nei momenti in cui il
gioco legge dati (i tempi del present non c'entrano).

Nota sul limite di FPS: P3R ha `FrameRateLimit=120` e `bUseVSync=True` nel suo
`GameUserSettings.ini`. Nelle prime scene stava a 60 (limite di scena), a scuola è passato
a 120. Il nostro cap automatico (200 - 3 = 197) non è mai stato raggiunto, quindi non ha
toccato nulla del gioco.

## Cosa ho corretto dopo questo test

1. **`d3d12.dll` opzionale** (vedi sopra): `install.ps1 -DxgiOnly` copia solo `dxgi.dll` e
   l'ini, rimuove una vecchia copia del nostro proxy `d3d12.dll`. README aggiornato.
2. **Soglia hitch automatica sbagliata.** Con `hitch_ms=0` la soglia era `1500 / cap`: con cap
   197 dava 7.6 ms, e a 60 FPS (16.7 ms per frame) ogni frame risultava un hitch. Le prime
   righe del log dicevano `hitch>7.6ms=600 (100.00%)`, inutile. Ora la soglia è 1.5 volte il
   periodo reale misurato (media esponenziale degli intervalli tra Present, gli outlier non
   la spostano). Dopo la correzione, stessa scena a 60 FPS: `hitch>25.0ms=0 (0.00%)`.
3. **Tetto allo spin adattivo.** A 120 FPS lo spin cresceva fino a 1000 us (il massimo di
   allora), il 12% di un frame. Ora il tetto è `min(spin_max_us, 5% del periodo reale)` e il
   default di `spin_max_us` è 500. A 120 FPS non si supera ~416 us.

## Cosa non ho verificato

- Nessun confronto prima/dopo in gioco con `config/ludex-dx12-baseline.ini`. La baseline è
  pronta ma non l'ho giocata: i numeri sopra sono solo con il layer attivo.
- Tartarus e combattimenti: con un profilo nuovo servono un paio d'ore di prologo. Il test
  copre dormitorio e scuola, non le scene pesanti.
- Latenza vera (click-to-photon): servirebbe PresentMon o CapFrameX con la latenza GPU.
- Giochi con factory presa da `GetParent` e anti-cheat: non toccati.

## Come rifare il test

```powershell
cmake -S ludex-dx12 -B ludex-dx12/build -G "Visual Studio 17 2022" -A x64
cmake --build ludex-dx12/build --config Release
ctest --test-dir ludex-dx12/build -C Release --output-on-failure

# solo dxgi.dll per P3R
.\tools\install.ps1 -GameDir "D:\Games\Persona 3 Reload\P3R\Binaries\Win64" -DxgiOnly
```

Poi avvia il gioco, gioca la scena, e leggi `ludex-dx12.log` accanto all'exe. Per il
prima/dopo copia `config/ludex-dx12-baseline.ini` come `ludex-dx12.ini` e ripeti la stessa
scena: nel log devono comparire `max_frames_in_flight=0 fps_cap=0`.
