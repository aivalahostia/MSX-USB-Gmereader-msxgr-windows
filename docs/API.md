# API de MSXGr.dll

Les funcions són les de la DLL original d'ASCII, amb convenció de crida **cdecl** i noms sense decoració. Les signatures vénen del `msxgr.h` no oficial de Vincent van Dam (grdump); l'API original no està documentada oficialment, així que algun detall pot diferir.

| Funció | Resultat |
|---|---|
| `int MSXGR_Init(void)` | `0` si va bé (encara que no hi hagi cap lector connectat) |
| `void MSXGR_Uninit(void)` | allibera el lector i libusb |
| `char *MSXGR_Err2Str(int err)` | text de l'error |
| `int MSXGR_GetVersion(void)` | `0x01000006` (com l'original) |
| `void MSXGR_SetDebugMode(int)` | `1` crea `msxgrlog.txt` al costat de la DLL |
| `int MSXGR_SetEventNotification(int)` | no fa res (retorna `0`) |
| `int MSXGR_IsSlotEnable(int slot)` | `1` si hi ha un lector a la ranura (0–15) |
| `int MSXGR_GetSlotStatus(int slot, int *buf)` | omple 3 enters (`buf[0..2]`) |
| `int MSXGR_ReadMemory(int slot, char *buf, int addr, int len)` | llegeix memòria |
| `int MSXGR_WriteMemory(int slot, char *buf, int addr, int len)` | escriu memòria |
| `int MSXGR_ReadIO(int slot, char *buf, int port, int len)` | llegeix ports d'E/S |
| `int MSXGR_WriteIO(int slot, char *buf, int port, int len)` | escriu ports d'E/S |

**Funció afegida** (no existeix a l'original): `const char *MSXGR_OpenReplacement(void)` retorna un text que identifica aquesta implementació. Les eines de prova la fan servir per distingir-la de la DLL original.

**Codis d'error:** `0` correcte · `-1` error USB · `-2` ranura o paràmetres no vàlids (inclou `addr + len > 0x10000`) · `-3` biblioteca no inicialitzada.

**Número de ranura.** És el primer byte de l'estat que retorna el lector (per al lector provat, `1`).

**Memòria cau de lectura.** Les lectures de menys de `cache_line` bytes (per defecte 1024) es serveixen d'una cau de 64 línies; qualsevol escriptura (memòria o E/S) la buida sencera. Es configura a `MSXGr.ini` (`cache_line=0` la desactiva).

**Concurrència.** Totes les crides estan protegides per un únic pany; es poden fer servir des de diversos fils.

**Redescobriment del lector.** Si en iniciar no hi havia cap lector, `MSXGR_IsSlotEnable` torna a buscar-lo com a màxim un cop per segon.

**No s'exporten** les variants `MSXGRVB_*` (Visual Basic).
