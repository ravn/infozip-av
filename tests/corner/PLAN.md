# corner.zip — cross-platform decompression regression test

Primært mål: eksercere unzip's dekompressionsstier i deres kroge med ét
arkiv, hvor både CRC-verifikation og fuld ekstraktion kan testes
deterministisk fra platform til platform. Startpunkt: Store + Deflate
(de metoder både macOS `zip` 3.0 og Xtro-ZIP's egen `zip` kan producere);
Shrink/Reduce/Implode/AES tilføjes senere når tool-chain understøtter dem.

## To-tier test

1. **`tests/test_corner_test.py`** — kører `unzip -t corner.zip`, diff'er
   stdout mod `expected_t_output.txt`, verificerer exit 0. **Ingen disk,
   ingen FS-afhængighed, ingen timestamp-check.** Primær sikring af
   dekompression + CRC32 + arkivstruktur. Universalt — virker overalt
   hvor `unzip -t` kan køres (macOS, Linux, DOS via emu2, CP/M-86 via
   emu2-cpm86, MAME).

2. **`tests/test_corner_extract.py`** — kører `unzip -o corner.zip -d
   out/`, stat'er hver fil, verificerer `(size, crc32, mtime)` mod
   `expected_extract.json`. **Platform-conditional mtime-check** — se
   nedenfor om CCP/M-86.

## Arkivindhold (16 entries, ca. 100 KB udpakket)

8.3 filnavne så arkivet uden videre fungerer på CP/M-86-FS.

| # | Fil | Størrelse | Metode | DOS timestamp | Hvorfor |
|---|---|---|---|---|---|
| 1 | `EMPTY.TXT` | 0 | Store | 1980-01-01 00:00:00 | Zero-byte entry, DOS epoch |
| 2 | `ONE.TXT` | 1 | Store | 1980-01-01 00:00:02 | Min increment (2 sek) |
| 3 | `BUF511.DAT` | 511 | Deflate -6 | 2000-02-29 12:00:00 | Just under INBUFSIZ=512 + skudår |
| 4 | `BUF512.DAT` | 512 | Deflate -6 | 2000-03-01 00:00:00 | Præcis INBUFSIZ |
| 5 | `BUF513.DAT` | 513 | Deflate -6 | 2000-12-31 23:59:58 | Just over + år-slut |
| 6 | `W8K-1.DAT`  | 8191 | Deflate -6 | 1999-12-31 23:59:58 | Just under DOS16 WSIZE=8192, pre-Y2K |
| 7 | `W8K.DAT`    | 8192 | Deflate -6 | 2000-01-01 00:00:00 | Præcis WSIZE, Y2K |
| 8 | `W8K+1.DAT`  | 8193 | Deflate -6 | 2026-06-15 12:00:00 | Just over WSIZE |
| 9 | `BIG16K.DAT` | 16384 | Deflate -6 | 2026-06-15 12:00:00 | 2×WSIZE wrap-around |
| 10 | `BIG64K.DAT` | 65535 | Deflate -6 | 2099-12-31 23:59:58 | DOS 16-bit size_t-kant + høj DOS-dato (ikke 2107-kanten, se note) |
| 11 | `REPEAT.DAT` | 10000 | Deflate -9 | 2026-06-15 12:00:00 | Max ratio ("ABCDEFGH"×1250), lange back-refs |
| 12 | `REPEAT1.DAT` | 10000 | Deflate -1 | 2026-06-15 12:00:00 | Samme indhold, fast Huffman (-1) |
| 13 | `RANDOM.DAT` | 8000 | Store | 1987-10-19 09:30:00 | Pseudo-random, store-method |
| 14 | `BYTES256.BIN` | 256 | Deflate -6 | 1990-05-15 14:30:00 | 0x00..0xFF cycle, hele byte-range i CRC |
| 15 | `BINTXT.DAT` | 1024 | Deflate -6 | 1995-03-20 08:45:00 | Blandet binary+ASCII |
| 16 | `CRLF.TXT` | ca. 500 | Deflate -6 | 2010-09-12 16:20:00 | CRLF line endings |

### Kant-cases dækket
- **Zero-byte entry** (header-kant)
- **1-byte entry** (min komprimerbart)
- **INBUFSIZ ± 1** (512-byte buffer-kant, 3 filer)
- **WSIZE (DOS16=8192) ± 1** (sliding window-kant, 3 filer)
- **2×WSIZE** (window-wraparound)
- **64 KB - 1** (DOS 16-bit size_t-kant, max DOS format date)
- **DOS epoch** (1980-01-01 00:00:00, første DOS-dato)
- **Høj DOS-dato** (2099-12-31 23:59:58; den ægte DOS max 2107-12-31 er
  udskudt — macOS unzip 6.00 har en off-by-one-day bug præcis dér. Separat
  test-TODO når den bug er sporet)
- **2-sek alignment** (00:00:02 — min increment)
- **Skudår 2000** (year%400==0 edge case)
- **Y2K** (1999→2000 overgang)
- **Pre-Y2K** (højeste 20. århundrede)
- **Max compression ratio** (`-9` dynamic Huffman + lange back-references)
- **Fast compression** (`-1` fast Huffman)
- **Store** (unzip skal respektere, ikke forsøge inflate)
- **Hele byte-range** (0x00..0xFF, CRC32 på alle 8 bits)
- **Binary + text mix** (ikke kun ASCII)

### Udskudt til senere udvidelse
- **AES-krypterede entries** — kræver password-håndtering + Xtro-ZIP's zip
  (macOS `zip` producerer ZipCrypto, ikke AES). Separat `corner-crypt.zip`.
- **Shrink/Reduce/Implode** (methods 1-6) — kræver ekstern PKZIP-værktøj
  som `johnsonjh/pkstuff`. Separat `corner-legacy.zip`.
- **Deflate64/Bzip2/LZMA/Zstd/PPMd/LZFSE** — explicit `-DNO_*` i DOS16
  build; ikke supporteret, så ikke relevant for dette arkiv.

## Timestamps — platform-forskelle

### ZIP (DOS format)
- **Epoch**: 1980-01-01
- **Opløsning**: 2 sekunder
- **Encoding**: Packed bitfields (word date + word time)
- **Range**: 1980 – 2107

### CCP/M-86 (SFCB — Special FCB)
- **Epoch**: 1977-12-31 (day 1 = 1978-01-01)
- **Opløsning**: **1 minut** (sekunder ikke lagret)
- **Encoding**: 2 BCD digits per felt
- **Range**: 1978 – ca. 2157
- **Reference**: *Concurrent CP/M Programmer's Reference Guide Jan 1984*,
  kapitel 2.8 ("File Date and Time Stamps: SFCBs") + T_GET-fn 105.
- **Konsekvens**: ZIP `12:00:02` bliver `12:00` på CCP/M-86 (sekunder
  droppet). Pre-1980 dates i SFCB kan ikke repræsenteres i ZIP, men vi
  bruger ingen her.
- **Aktuel port-status (2026-12-06)**: `src/unzip60/cpm86/cpm86.c`'s
  `close_outfile()` bevarer IKKE timestamps — den kalder bare `fclose()`.
  Kommentaren der siger "Plain CP/M-86 has no timestamps" er korrekt
  for plain CP/M-86 1.x men FORKERT for CCP/M-86. Timestamp-preservation
  er et separat porterings-arbejde.

### Konsekvens for `test_corner_extract.py`
- **macOS/Linux/Windows/BSD**: Full mtime-check, nøjagtig til 2-sek
  (matcher ZIP-format).
- **DOS via emu2**: Full mtime-check (DOS native-format).
- **CCP/M-86**: Mtime-check **SKIPPED** (platform-conditional flag)
  indtil cpm86.c-port opdateres med SFCB-support.

Når CCP/M-86-mtime-support senere tilføjes: ændr oracle til
minute-aligned-timestamps (strip sekund-delen) for CP/M-86 subset.

## Determinisme — kilder neutraliseret

`corner.zip` skal være byte-identisk fra regeneration til regeneration
på tværs af udvikler-maskiner.

| Kilde til variation | Neutralisering |
|---|---|
| Entry-timestamps (mtime) | Eksplicit `touch -t YYYYMMDDHHmm.SS` per fil, dokumenteret i `regenerate.sh` |
| Entry-rækkefølge | Eksplicit alfabetisk sort via shell-pipe |
| Extra fields (Unix UID/GID) | `zip -X` undertrykker |
| Creator byte / "made by" | Fast for Info-ZIP 3.0; dokumenteret som pin |
| Deflate output-bits | Deterministisk for samme input + samme Info-ZIP version |
| CRC32 | Deterministisk function af bytes |
| File permissions | `chmod 644` på hver fil før zip |
| Content pseudo-random | `python3 -c 'random.seed(42)'`-seedet |
| Content statisk | Mønstre som `"ABCDEFGH"×1250`, `bytes(range(256))` — deterministiske |

**Pinned toolchain**: macOS `/usr/bin/zip` (Info-ZIP 3.0, July 2008,
Apple-modified). Alternativt Xtro-ZIP's egen `zip` når den er bygget.
Begge producerer standard Store+Deflate der læses af enhver unzip. Hvis
disse giver forskellige bytes, dokumenteres det i scriptet og `corner.zip`
pinnes til én af dem.

**Verifikation**: `regenerate.sh` kører to gange og `cmp` på de to
outputs; afviger de, afbrydes med fejl.

## Filer under `tests/corner/`

```
tests/corner/
├── PLAN.md                     # dette dokument (self-contained spec)
├── README.md                   # kort brug-introduktion (genereret)
├── regenerate.sh               # deterministisk builder
├── content/                    # kildemateriale, committed
│   ├── EMPTY.TXT               # 0 bytes
│   ├── ONE.TXT                 # 1 byte "X"
│   ├── BUF511.DAT              # 511 bytes
│   ├── BUF512.DAT
│   ├── BUF513.DAT
│   ├── W8K-1.DAT
│   ├── W8K.DAT
│   ├── W8K+1.DAT
│   ├── BIG16K.DAT
│   ├── BIG64K.DAT
│   ├── REPEAT.DAT              # 10 KB "ABCDEFGH"×1250
│   ├── REPEAT1.DAT             # samme indhold
│   ├── RANDOM.DAT              # 8 KB random.seed(42)
│   ├── BYTES256.BIN            # bytes(range(256))
│   ├── BINTXT.DAT
│   └── CRLF.TXT
├── corner.zip                  # frossen output (committed)
├── expected_t_output.txt       # frossen `unzip -t` stdout
└── expected_extract.json       # frossen oracle: {file: {size, crc32, mtime_iso, method}}
```

## Byggesekvens (lokalt arbejde)

1. Commit PLAN.md (dette dokument) — konkret spec før noget bygges
2. Skriv `regenerate.sh` + content-genereringen
3. Kør `regenerate.sh` → producerer `content/*`, `corner.zip`,
   `expected_t_output.txt`, `expected_extract.json`
4. Verificer determinisme: kør scriptet to gange, `cmp corner.zip
   corner.zip.second` → exit 0
5. Commit content-mappen + arkiv + oracles
6. Skriv `test_corner_test.py` (tier 1) — commit
7. Skriv `test_corner_extract.py` (tier 2) — commit
8. Kør begge tests med host `/usr/bin/unzip` → PASS
9. Push branch, bruger PR mod `pkav`
