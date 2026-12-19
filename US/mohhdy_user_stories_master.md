# MOHHDY - Plan de Développement par User Stories

> **État réel (août 2026).** Document de **vision / planification MOHHDY**, pas le backlog du prototype. Le code i386 (shell Ring 3, overlay ATA, GPT-2 optionnel) est décrit dans [mohhdy_us.md](mohhdy_us.md) et [docs/ETAT_REEL.md](../docs/ETAT_REEL.md).
> Les titres US-001...US-120 ci-dessous **divergent** souvent des fichiers `individual_us/` (numéros 023-025 en double ; US-031+ des fichiers != navigateur-OS du maître). Ne pas traiter cette liste comme un sprint board.

## Vue d'Ensemble du Projet

**Mohhdy** est le nom produit unique : le SE agentique autonome. Ce document conserve le plan de vision historique (user stories) du prototype guest, sans second nom de projet et sans piste "Agent Support" distincte. Il ne decrit pas l'etat livre : voir [mohhdy_us.md](mohhdy_us.md) (guest) et [docs/ETAT_REEL.md](../docs/ETAT_REEL.md). Capacites OS : [mohhdy_agent_support_web.md](mohhdy_agent_support_web.md).

### Vision MOHHDY

MOHHDY sera le premier système d'exploitation où l'intelligence artificielle constitue le cœur même du système, capable de comprendre les instructions utilisateur en langage naturel et de réagir en conséquence. Le système fonctionnera avec un modèle d'IA réduit en local et pourra se connecter à des modèles plus puissants en ligne, créant un écosystème d'intelligence distribuée.

### Caractéristiques Révolutionnaires

- **IA au Cœur** : L'intelligence artificielle est intégrée nativement dans le noyau du système
- **Langage PromptMessage** : Langage universel pour programmer et communiquer avec le système
- **Multi-Plateforme Unifié** : Un seul OS pour desktop, mobile, et tous environnements
- **Navigateur Amélioré** : Système de fichiers basé sur un navigateur web avancé
- **Réseau Distribué** : Interconnexion P2P inspirée de BitTorrent et gRPC
- **Économie Collaborative** : Système de points pour partager les ressources communautaires

## Méthodologie de Développement

### Structure des User Stories

Chaque User Story suit la structure suivante :
- **Identifiant** : Code unique (US-XXX)
- **Titre** : Description concise de la fonctionnalité
- **En tant que** : Rôle utilisateur concerné
- **Je veux** : Fonctionnalité désirée
- **Afin de** : Valeur métier apportée
- **Critères d'Acceptation** : Conditions de validation
- **Spécifications Techniques** : Détails d'implémentation
- **Dépendances** : Liens avec autres US
- **Estimation** : Complexité et effort requis

### Phases de Développement

Le développement MOHHDY est organisé en 8 phases principales :

1. **Phase Foundation** : Migration et modernisation du noyau MOHHDY
2. **Phase AI Core** : Intégration de l'IA au niveau système
3. **Phase Web Runtime** : Développement du navigateur-OS
4. **Phase PromptMessage** : Création du langage universel
5. **Phase P2P Network** : Implémentation du réseau distribué
6. **Phase Multi-Platform** : Adaptation multi-plateforme
7. **Phase Collaborative** : Système de points et économie
8. **Phase Production** : Optimisation et déploiement

## Index des User Stories

### Phase 1 - Foundation (US-001 à US-015)
- US-001 : Migration du noyau MOHHDY vers architecture microkernel
- US-002 : Implémentation du gestionnaire de ressources intelligent
- US-003 : Développement du système de sécurité adaptatif
- US-004 : Création du framework de plugins modulaires
- US-005 : Intégration du système de logging distribué
- US-006 : Développement de l'API système unifiée
- US-007 : Implémentation du gestionnaire de configuration dynamique
- US-008 : Création du système de mise à jour automatique
- US-009 : Développement du moniteur de performance intelligent
- US-010 : Intégration du système de sauvegarde distribuée
- US-011 : Création du gestionnaire d'erreurs prédictif
- US-012 : Développement de l'interface de diagnostic avancée
- US-013 : Implémentation du système de compatibilité legacy
- US-014 : Création du framework de test automatisé
- US-015 : Développement de la documentation interactive

Etat US-001 (17 octobre 2026, lot 8). Ferme sur l'image par defaut (decision argumentee, a valider par le proprietaire). Le dernier pilote de peripherique a chemin de donnees encore en Ring 0, la tablette USB UHCI, tourne en Ring 3 (`bin/usbdriver`, service `usb-driver` epingle a ce binaire). DMA borne sans IOMMU : le noyau possede la liste de trames et la page d'ordonnancement (QH + 8 TD), ecrit chaque TD apres verification (tampon dans la page de donnees du pilote, liens dans la page d'ordonnancement, pas de cycle), USBCMD et FLBASEADD restent hors du bitmap d'E/S du pilote ; a la mort du pilote le noyau arrete le controleur puis le superviseur relance le pilote (budget 4). Plus aucun sondage Ring 0 de la tablette. Restent noyau, par conception : PIC, PIT, entrees d'IRQ, console du debut de boot, mode panique, sondes PCI de debut de boot (UHCI, NE2000). L'image legacy de comparaison garde le NIC Ring 0 (non livree). Preuve : `make qemu-usb-driver` (sonde de bornes refusee, rapports QMP, devrogue -180, kill : arret puis relance), `make qemu-osui-gui` (clics tablette via le pilote Ring 3), `test_usb_dma`, `test_device_service`.

Etat US-001 (17 octobre 2026, lot 7). Ouvert, plus etroit, decision de non-fermeture documentee. La console texte VGA est peinte par le pilote Ring 3 `bin/vgadriver` (service `vga-driver`) : page texte 0xB8000 mappee en ecriture dans sa seule tache, ports CRTC 0x3D4/0x3D5 dans son bitmap d'E/S TSS, trames prises par `OS_DEV_OP_VGA_TAKE`. Repli Ring 0 honnete : debut du boot (avant la reclamation), apres la mort du pilote jusqu'a la reclamation du pilote relance, blocage de 5 ticks, faute noyau ; trames comptees. Le modele de console (lignes, historique, curseur) reste noyau. Restent Ring 0 : pilote UHCI de la tablette USB (DMA, non deplace), chemin NE2000 de l'image legacy de comparaison. Noyau irreductible assume : PIC, PIT, entrees d'IRQ, peinture du debut de boot, mode panique. Preuve : `make qemu-input-drivers` (etape 8, memoire video relue par `pmemsave`), `test_device_service`, `test_io_bitmap`, `test_vga_console`.

Etat US-001 (17 octobre 2026, lot 6). Ouvert, plus etroit. Souris PS/2 prouvee en QEMU (mouvement relatif et bouton QMP, paquets via `bin/ps2driver`, sommes verifiees dans `devices`). Desynchronisation de Shift a la mort du pilote corrigee : le pilote publie Shift/Caps (evenements `OS_INPUT_EV_MODS`), le noyau les garde a la mort du pilote et le pilote relance repart de cet etat ; QEMU : Shift tenu pendant le `kill` du pilote donne `B`, puis `b` apres relache. Restent Ring 0 : PIC, PIT, VGA texte, sondes de debut de boot. Preuve : `make qemu-input-drivers`, `test_ps2_decode`.

Etat US-001 (17 octobre 2026, lot 5). Ouvert, plus etroit. Le controleur PS/2 (clavier/souris) et COM1 sont pilotes par des pilotes Ring 3 supervises : `bin/ps2driver` (service `ps2-driver`) et `bin/serialdriver` (service `serial-driver`), lies a leurs binaires, lances au boot en priorite HIGH, avec seulement les ports 0x60/0x64 et 0x3F8-0x3FF dans leur bitmap d'E/S TSS apres la reclamation `SYS_DEVICE_SERVICE`. Repli Ring 0 honnete : avant la reclamation (debut du boot), apres la mort d'un pilote jusqu'a la reclamation du pilote relance, pilote bloque (5 ticks), file pleine, et fautes CPU (mode panique). Souris : decodeur prouve par tests unitaires seulement. Preuve : `make qemu-input-drivers`, `test_device_service`, `test_ps2_decode`, `test_io_bitmap`.

Etat US-001 (17 octobre 2026, lot 4). Ouvert, plus etroit. L'enumeration PCI est un worker Ring 3 : `bin/pcidriver` (service `pci-driver`, lie a ce binaire) est lance au boot, n'a que les ports 0xCF8-0xCFF dans son bitmap d'E/S TSS, enumere les bus 0-7 et publie l'inventaire (`SYS_PCI_SERVICE` 157). Apres la remise, les lectures de configuration Ring 0 sont refusees et comptees (`ring0denied`) et le noyau lit les BAR (framebuffer VGA) dans l'inventaire publie. Supervision paresseuse : un publieur mort est detecte a la requete suivante et relance (budget 4). `lspci`, `pci-rescan` (IPC). Preuves : `test_pci_service`, `test_io_bitmap`, `make qemu-pci-driver` (CI). Restent Ring 0 : sondes de debut de boot (tablette USB, NE2000 sur l'image legacy), PIC, PIT, PS/2, VGA texte, serie.

Etat US-001 (17 octobre 2026, lot 3). Ouvert, plus etroit. Les journaux de montage (LBA 4222-4223) et d'evenements (LBA 4224) sont lus par `bin/atadriver` Ring 3 et remis au noyau (`OS_ATA_FS_INSTALL` types 4 et 5, une fois par boot). `ata-status` imprime `jkread 0 jinst 2`. Sans disque IDE, aucun acces port pour les journaux. L'image legacy lie `boot_storage_strict.o` : montage FAT de boot, overlay et journaux viennent de Ring 3 sur les deux images. L'image legacy garde le NIC Ring 0 : c'est le noyau de comparaison de `NET_RING0_FALLBACK`, pas une image livree. Restent Ring 0 : PIC, PIT, PS/2, VGA, serie, PCI, `usb_tablet`. Preuve : `make strict-image-check`, `make qemu-ata-driver`, `make qemu-foundation-steps`.

Etat US-001 (15 octobre 2026, lot 2). Ouvert. Les deux images lient `ata_identify_absent.c` et `fat_pio_fallback_absent.c` : `kernel_ring0_ata_identify` et `kernel_ring0_fat_pio_fallback` sont absents de `build/mohhdy.bin` et de `build/mohhdy-netlegacy.bin`. L'image legacy garde le NIC Ring 0 et `kernel_ring0_boot_fat_mount`. `bin/atadriver` envoie IDENTIFY. Apres sa mort le noyau rearme le canal s'il est BSY ou DRQ, gare le store, relance `bin/atadriver` (budget 4) et rend le budget quand ce pid publie le store. `fatkpio` reste 0. Le journal de regime permanent passe par le RPC du pilote quand l'appelant peut attendre. La lecture du journal au boot, avant tout pilote, et le chargement overlay au boot restent Ring 0. Preuve : `make strict-image-check`, `make qemu-ata-driver`. Restent Ring 0 : cette lecture de boot, ce chargement overlay, PIC, PIT, PS/2, VGA, serie, PCI, `usb_tablet`, et le montage FAT de boot de l'image legacy.

### Phase 2 - AI Core (US-016 à US-030)
- US-016 : Intégration du moteur IA local TensorFlow Lite
- US-017 : Développement du système de compréhension du langage naturel
- US-018 : Création du gestionnaire de modèles IA distribués
- US-019 : Implémentation du système d'apprentissage fédéré
- US-020 : Développement de l'orchestrateur cloud-edge
- US-021 : Création du système de prédiction comportementale
- US-022 : Intégration de l'IA conversationnelle avancée
- US-023 : Développement du système d'optimisation automatique
- US-024 : Création du gestionnaire de contexte intelligent
- US-025 : Implémentation du système de recommandations
- US-026 : Développement de l'IA de sécurité proactive
- US-027 : Création du système d'adaptation d'interface
- US-028 : Intégration de l'IA de gestion des ressources
- US-029 : Développement du système d'analyse prédictive
- US-030 : Création de l'IA de support utilisateur

Etat Phase 2 (17 octobre 2026, lot 9; inventaire dans `docs/lot9_plan.md`). US-016 a US-030 restent ouverts : specifications seulement (TensorFlow Lite, NLU a 90 %, modeles distribues, apprentissage federe, cloud-edge, services IA au-dela de l'assistant GPT-2 local). Non faisables hors ligne dans ce lot.

### Phase 3 - Web Runtime (US-031 à US-045)
- US-031 : Développement du navigateur-OS intégré
- US-032 : Création du gestionnaire d'applications web natives
- US-033 : Implémentation du système de fichiers web
- US-034 : Développement de l'explorateur de fichiers web
- US-035 : Création du gestionnaire de médias web
- US-036 : Intégration des Progressive Web Apps (PWA)
- US-037 : Développement du système de synchronisation web
- US-038 : Création du gestionnaire de cache intelligent
- US-039 : Implémentation du système de sécurité web
- US-040 : Développement de l'interface responsive universelle
- US-041 : Création du système de thèmes adaptatifs
- US-042 : Intégration des Web Components
- US-043 : Développement du gestionnaire de performances web
- US-044 : Création du système d'accessibilité web
- US-045 : Implémentation du débogueur web intégré

Etat Phase 3 (19 December 2026, lot 158, PR 318). US-031 partial, phase3_complete=false. First gap of Lot 157 closed: streaming kernel pipes (kernel/pipe.c, SYS_PIPE 166, 16 pipes x 4096-byte ring buffers, cooperative blocking, EOF and OS_PIPE_BROKEN cleanup) connect concurrent spawned Ring 3 ELF stages on the single shared shell path (userspace/shell_stream.c); QEMU proves >23 KiB streaming (pipeseq 5000 | pipeupper | pipecount) and broken-pipe early stop (pipeyes | pipehead 5). The browser reader link-density fix (userspace/wf_score.c) keeps multi-row search table links at 1x and 2x. The shell gains POSIX redirections (>, >>, <, <<<, 2>, 2>&1, &>) and freestanding jq, csv, envsubst, colrm, sponge, semver, ini, diff3, diffstat, cronexpr and urlparse. Every window type passes the shared chrome at 1x and 2x in parallel QEMU boots. First gap for Lot 159: shell job control and background pipelines plus streaming mixed builtin-and-ELF stages. Details: docs/lot158_plan.md.

Etat Phase 3 (12 December 2026, lot 157, PR 317). US-031 partial, phase3_complete=false. Spawned Ring 3 ELF programs sit in shell pipelines and in awk (cmd | getline, print | cmd, system()): they read the stage input through SYS_STDIN_READ or SYS_GETS and their output is captured into the next stage, on the one shell path, typed in QEMU, and xargs runs its lines on the same path. paste, fold, nl, uniq and tac follow coreutils. Spawned programs get their full argv. POSIX ed, patch, pr and csplit join the shell. The browser lays out and keeps POST search answers in history, follows links from the console and searches a wiki on its own wiki, verified live on DuckDuckGo Lite and Wikipedia; live Google stops at its enablejs wall. First gap for Lot 158: streaming kernel pipes between spawned stages. Details: docs/lot157_plan.md.

Etat Phase 3 (12 December 2026, lot 156, PR 315). US-031 partial, phase3_complete=false. The JavaScript intern table is collected: dead atoms leave the bounded table (7168), built-in names are pinned, and a page makes 200000 distinct keys in QEMU. fetch enforces RequestInit integrity (Subresource Integrity) and redirect, and 'manual' or 'error' stop in the network hook without fetching the target; mode, credentials, cache, referrer and keepalive stay simulated. The text tools take POSIX quoting and awk gains sub, gsub, match, sprintf, getline, output files, binary64 numbers with exact printf %f %e %g, math built-ins, array parameters, close(), cmd | getline and system(), and the shell gains md5sum, sha1sum, sha512sum, sha384sum, b2sum, cksum, expand, unexpand and base32, shell pipelines with tee, awk print | cmd and bc (with arrays, ibase / obase and the -l math library s c a l e j, checked against GNU bc 1.07.1) and paste, fold, nl, uniq and tac as coreutils, typed in QEMU. Every window type passes the shared chrome at 2x with minimize and dock restore. First gap for Lot 157: spawned guest programs in pipelines. Details: docs/lot156_plan.md.

Etat Phase 3 (12 December 2026, lot 155, PR 314). US-031 partial, phase3_complete=false. The guest network send path carries up to 8192 bytes per call through the kernel relay ring (was 72), with the kernel rights model unchanged; a 3 MiB chunked upload takes about 3.7 s in QEMU. The shell gains text tools (diff -u, cmp, seq, tr, base64, xxd and others) and file tools (find, du, tree, basename, dirname, realpath), sed with a bounded POSIX regex engine, expr, calc, factor, printf, od, strings, cal, column, join, numfmt and an integer awk on one code path for console and GUI terminal. First gap for Lot 156: JavaScript atom collection. Details: docs/lot155_plan.md.

Etat Phase 3 (6 December 2026, lot 153, PR 312). US-031 partial, phase3_complete=false. Page scripts and the js REPL gain engine abort signals (AbortSignal.any, timeout, the pipeTo signal and WritableStreamDefaultController.signal), ArrayBuffer detach, transfer and resizable buffers, structuredClone transfer, byte stream transfers, the Request class with ReadableStream request bodies (read then sent, simulated streaming), the Iterator helpers, live URLSearchParams and FormData iterators, and CompressionStream / DecompressionStream on a hand-written DEFLATE codec. The shell gains gzip, gunzip, zcat, tar and zip / unzip (64 KiB VFS bound), and the file explorer's [Zip] runs the same code. First gap for Lot 154: garbage collection inside a long run. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot153_plan.md.

Etat Phase 3 (5 December 2026, lot 152, PR 311). US-031 partial, phase3_complete=false. Intl time zones keep their rule history from 1970 (82 zones, checked against every node offset change 1970-2037) and gain the generic zone names (shortGeneric, longGeneric). Page scripts and the js REPL gain the public-key SubtleCrypto algorithms (RSASSA-PKCS1-v1_5, RSA-PSS, RSA-OAEP, ECDSA and ECDH on P-256/384/521, Ed25519, X25519; raw, spki, pkcs8 and jwk) and byte streams (BYOB readers, autoAllocateChunkSize; Blob.stream by part). The chat and editor windows are minimized and restored from the dock at 2x in QEMU. The pipeTo signal, stream request bodies and live FormData iterators stay open (first gap for Lot 153: the stream abort signal). US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot152_plan.md.

Etat Phase 3 (5 December 2026, lot 151, PR 310). US-031 partial, phase3_complete=false. The engine ends the outer table at a nested table, as an HTML parser does. Page scripts and the js REPL gain WHATWG Streams, Blob.stream, the secret-key SubtleCrypto algorithms (HMAC, AES-GCM/CBC/CTR/KW, PBKDF2, HKDF) Intl time zones (the current daylight saving rule for every year) and the it-IT and pt-BR locales; page scripts gain Response.body, Response.formData and FormData File values. The editor window passes the shared chrome check at 2x. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot151_plan.md.

Etat Phase 3 (4 December 2026, lot 150, PR 309). US-031 partial, phase3_complete=false. Page scripts and the js REPL gain typed arrays, DataView, TextEncoder/TextDecoder, Intl (five locales, UTC), crypto.getRandomValues, randomUUID and subtle.digest (seeded from the guest entropy), Blob, File and FileReader; page scripts gain MutationObserver, URL.createObjectURL with fetch of blob: URLs, and Response.blob/arrayBuffer/bytes. The engine lays out a table nested directly in a table, section or row after the outer table instead of refusing it. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot150_plan.md.

Etat Phase 3 (17 November 2026, lot 113, PR 270 merged). US-031 partial, phase3_complete=false. The guest runs a bounded JavaScript subset in Ring 3 (wf_js*.c: software binary64, ES5 plus let/const, arrows, classes, destructuring, template literals, regular expressions, JSON, Map/Set, a fixed-clock Date; no generators, async, Promise, Symbol or eval). `js CODE` is a REPL in the shell and the GUI; with `web-js on` (off by default) the inline scripts of a fetched HTML page run against a bounded DOM (selectors, events, document.write, DOMContentLoaded/load, timers after load) before the reader; external scripts, fetch/XHR, layout values and events after load are not done. The sanitizer (US-039) still removes every script afterwards. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot113_plan.md.

Etat Phase 3 (13 November 2026, lot 94, base 8bc8ef5). US-031 partial, phase3_complete=false. The engine paints linear gradients at any angle and to a corner, and conic gradients, in at most 32 flat cells per box; quarter turns keep their bands. The reader passes any deg, turn or grad angle, writes radians as whole degrees and reads corners and conic-gradient(). US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot94_plan.md.

Etat Phase 3 (13 November 2026, lot 93, base ebb64fc). US-031 partial, phase3_complete=false. The reader simplifies sin(), cos(), tan(), asin(), acos(), atan() and atan2(), types and simplifies pow(), sqrt(), hypot(), log() and exp(), and reads the constants e and pi (infinity, -infinity and nan typed and kept); results are exact or computed in 62-bit fixed point and rounded to 1/10000, and registered values that use them are computed where they are declared. The engine is unchanged (quarter-turn gradients only). US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot93_plan.md.

Etat Phase 3 (13 November 2026, lot 92, base 4def6ce). US-031 partial, phase3_complete=false. The reader types and simplifies abs(), sign(), round(), mod() and rem(), types sin(), cos(), tan(), asin(), acos(), atan() and atan2() (kept as text), and computes registered numeric values that are one math function where they are declared (1/10000 steps; relative lengths kept as text). linear-gradient angles in radians within half a degree of a quarter turn are passed as whole degrees. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot92_plan.md.

Etat Phase 3 (12 November 2026, lot 91, base 0576849). US-031 partial, phase3_complete=false. The reader passes radial gradients with explicit radii, gradian angles, background-clip and background-origin and the box keywords of the background shorthand (the engine already drew them); @property takes syntaxes with up to four alternatives, '+' and '#' lists and keywords, and calc(), min(), max() and clamp() are type checked. Autofill adds a summer time rule (`autofill dst eu|us|au|off`, three fixed rules, no tz database) and runs the expiry before every offer list. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot91_plan.md.

Etat Phase 3 (12 November 2026, lot 90, base Lot 89 e051615). US-031 partial, phase3_complete=false. The reader passes background images and gradients (position, size, repeat, the shorthand split), list marker images, values up to 127 bytes and em/px and rem font sizes resolved in px; custom properties are computed where declared (24 names) and @property registrations are read; @scope lists hold six selectors, proximity counts 14 generations. Autofill dates each value, refreshes it when accepted from the list, expires on its own (`autofill expire`) and dates by a local time zone (`autofill tz`); public suffixes follow the PSL wildcard and exception rules (360 entries, not the full list). The net worker drains the NE2000 ring into a FIFO between relay ops. US-068/US-073: the shaping queue has 16 slots, class weights, an age limit and a per-peer cap (`p2p-shape`, single node). US-080: title bars follow the chrome scale and a TV without the underscan bit keeps a 2.5% safe area (no DDC, mode set unchanged). US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot90_plan.md.

Etat Phase 3 (10 November 2026, lot 89, in progress). US-031 partial, phase3_complete=false. The reader resolves calc(), min(), max() and clamp() in font-size, text-indent and letter-spacing and substitutes var() anywhere in a value (nested fallbacks, chains of 8, cycles invalid). @scope keeps the root with a second pseudo-class and takes start and end lists. Autofill sites compare UTF-8 hosts in their Punycode form; keys are dated by their last store and `autofill forget-older DAYS` forgets the stale ones. US-081: the desktop reports the measured paint time per dim level and the paint time not spent (battery simulated, no watts). US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. See docs/lot89_plan.md.

Etat Phase 3 (10 November 2026, lot 88, PR #246 merged). US-031 partial, phase3_complete=false. Autofill offers the values of the other hosts of a site (registrable domain from a short hand-written suffix list; IP hosts and hosting suffixes never share). Desktop panels trace each key on the serial line so the QEMU tests no longer type blind. The reader stylesheet handles @scope (limits, implicit root, proximity), the all shorthand, text-transform, white-space, background-color, list-style, font-size, text-indent and letter-spacing. A QEMU tablet test covers the chrome of every window type at two scales. US-080: a CEA TV sink sets a safe first-boot scale (no DDC, mode set unchanged). US-081: the idle desktop paints within the energy refresh budget, dims after power-dim seconds (battery simulated). US-068/US-073: the shaping queue keeps per-peer order, weights messages over puts and is fair between peers. US-076: the ARM kernel self-tests wf_regdom, the frame pacer and the TV scale. US-068/US-073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. Details: docs/lot88_plan.md.

Etat Phase 3 (9 November 2026, lot 87). US-031 partial, phase3_complete=false. The reader fetches external stylesheets (link and one @import level, 4 attempts) and applies a larger bounded sheet (selectors, var(), @media lists, @supports, cascade layers, revert-layer, revert, initial, inherit, unset). Script walls are named (enablejs, noscript, challenge, blocked, spa, browser) with a fallback URL when the page has one. Google with gbv=1, measured 2026-11-09, is still the enablejs page (93419 bytes). No JavaScript VM. The rendered page offers autofill on click; a field keeps three values, drawn as a list under it; one value can be forgotten (Delete in the list, autofill forget HOST NAME VALUE). US-068/US-073 stay partial (delay-gradient overuse detector on the probe path). US-076 stays partial (ARM self-tests of p2p_trend and the CEA parser). US-080 stays partial (CEA extension of the boot EDID parsed; no DDC). US-081 stays partial (unchanged). US-078 and US-097 stay simule. Details: docs/lot87_plan.md.

Etat Phase 3 (9 November 2026, lot 86). US-031 partial, phase3_complete=false. The reader applies a bounded site stylesheet (display:none, a few properties, min-width and max-width) when web-load or web-css on asks for it. web-fill offers remembered values. web-preview builds the GET or POST request. Page 5 draws the 16 Vietnamese letters that had no free byte, plus 72 more Latin letters. History, bookmarks, eight tabs, cookie expiry and a settings panel (scale, net, search engine) share one path. Google with gbv=1, measured 2026-11-09, is still the enablejs page (92874 bytes). No JavaScript VM. US-068/US-073 stay partial (eight open losses also cut the pacer). US-076 stays partial. US-080 stays partial (boot EDID week, serial, white point; no DDC). US-081 stays partial (a second idle quarters the refresh; battery simulated). US-078 and US-097 stay simule. Details: docs/lot86_plan.md.

Etat Phase 3 (9 November 2026, lot 85). US-031 partial, phase3_complete=false. Masonry-rows auto columns are sized from the column each item occupies after packing. A border side is 0..64 px. The reader keeps an article, a main, or a news/docs class (article-body, markdown-body, rst-content) and a header search form. GET and POST build the request; Wikipedia search forms use the API; a docs host is fetched as built. web-read prints the plain text. 78 Vietnamese and horn letters are drawn from the base glyph plus an accent (16 rarer forms stay the base letter). Fetch body is 384 KiB, still one static buffer. Wikipedia is the first search fallback; search-engine local does not use the network. Google with gbv=1 was measured again on 2026-11-09 and still returns the enablejs page. No JavaScript VM. US-068/US-073 stay partial (a late ack is not a confirmed loss; an outstanding loss slows the pacer). US-076 stays partial (ARM self-test of the composed letters). US-080 stays partial (the boot EDID block is visible through SYS_DISPLAY_INFO, including gamma, refresh and the monitor name; no DDC/I2C). US-081 stays partial (idle dim also halves a pace cap; battery still simulated). US-078 and US-097 stay simule. Roadmap statuses unchanged. Details: docs/lot85_plan.md.

Etat Phase 3 (9 November 2026, lot 84). US-031 partial, phase3_complete=false. The guest engine places masonry definite-first in two passes, keeps masonry-row height as the tallest packed column when grid-auto-flow is column, and resolves percentage min()/max()/clamp()/calc() border widths (capped at 8 px) and absolute insets against a masonry grid. No JavaScript VM. US-068/US-073 stay partial (a late probe ack still samples). US-076 stays partial (ARM self-test of p2p_bwe.c). US-078 and US-097 stay simule. Roadmap statuses unchanged. Details: docs/lot84_plan.md.

Etat Phase 3 (1 November 2026, lot 73). US-031 partial, phase3_complete=false. The guest browser plays animated GIFs (frames composed in Ring 3, advanced into the image atlas, no ABI change; web-anim), cuts paragraphs between columns (orphans, widows, break-inside), clamps lines (line-clamp, -webkit-line-clamp), and adds flow-root, inside list markers, small-caps (as capitals) and text-underline-offset. AES in TLS and in the kernel GCM is table-free (bitsliced S-box) against cache timing. No JavaScript VM. Roadmap statuses unchanged. Details: docs/lot73_plan.md.

Etat Phase 3 (1 November 2026, lot 72). US-031 partial, phase3_complete=false. The guest browser shows images (PNG with transparency, GIF first frame, JPEG baseline/progressive scaled 1/2..1/8, ICO, BMP) decoded in Ring 3 and drawn from a web atlas (OS_FB_WEB_IMAGE, SYS_VGA_BLIT 6), the favicon in the title and the address field, Greek, Cyrillic, Latin Extended-A and symbol text through five glyph pages of the one-byte display charset (616 glyphs, no new font engine), and pages in windows-1251, koi8-r/u, iso-8859-5/7 and windows-1253. TLS adds AES-256-GCM and ChaCha20-Poly1305, a constant-time P-256 ladder and keep-alive. No JavaScript VM; Google basic HTML (gbv=1) is still refused by Google (measured). US-076 partial: ARM self-tests add wf_aead.c and the glyph pages. Roadmap statuses unchanged. Details: docs/lot72_plan.md.

Etat Phase 3 (31 October 2026, lot 64). US-031 partial, phase3_complete=false. The same bounded guest engine adds writing-mode vertical-rl/vertical-lr for block containers (logical layout mapped to physical space, glyphs stacked upright), direction rtl and the dir attribute (start/end alignment, logical properties, flex, grid and table columns from the right, rtl list markers, list padding and text-indent; no bidi reordering), translucent radial-gradient stops as disjoint rings, dotted and dashed patterns along rounded corner arcs, background-image layers (comma lists), background-repeat space and round, the background shorthand with images, background-position edge offsets (3/4 values) and -x/-y longhands, list-style-image, background images on inline boxes, a bounded multi-column layout (column-count/width/gap/fill/ rule, column-span all, forced column breaks) and per-side and logical borders on boxes (border-<side>-width/style/color, border-inline/block and their sides, logical corner radii). Kernel, rights and shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM, new font engine or margin collapsing. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Margin collapsing remains absent. Roadmap statuses and the complete non-done assertion stay unchanged. Subset, remaining gaps, line counts and measured results: docs/lot64_plan.md.

Etat Phase 3 (30 October 2026, lot 63). US-031 partial, phase3_complete=false. The same bounded guest engine adds ::before/::after boxes with content strings, attr(), counter()/counters() (counter-reset/increment/set, CSS Lists 3 scoping) and quotes, numeric and named character references mapped to ASCII, overflow-x/overflow-y with clip/auto/scroll clipping, the white-space longhands, word-wrap and word-break keep-all/break-word, radial-gradient explicit sizes and "at <position>" centres, rotate by any whole degree (deg/grad/rad/turn) and skew painted as at most 8 row bands per rectangle with nested matrices composed when no clip separates them, rounded dashed and dotted borders (solid arcs, patterned straight parts) rounded overflow clips under transforms, preserved tabs with tab-size and white-space break-spaces. Kernel, rights and shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM, new font engine or margin collapsing. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Margin collapsing remains absent. Roadmap statuses and the complete non-done assertion stay unchanged. Subset, remaining gaps, line counts and measured results: docs/lot63_plan.md.

Etat Phase 3 (30 October 2026, lot 62). US-031 partial, phase3_complete=false. The same bounded guest engine adds alpha colours (rgb/rgba/hsl/hsla, #rgba, #rrggbbaa, transparent) with engine-side source-over compositing of translucent paint and opacity groups (the kernel painter still receives opaque colours), shaded groove/ridge/inset/outset borders, paint-time transforms (translate, scale, quarter-turn rotate) about transform-origin, outline and box-shadow (outer, inset, spread, two-layer blur), text-decoration, text-transform, text-shadow, text-overflow ellipsis, percentage margins and paddings against the containing block width (0 in intrinsic sizes), linear-gradient backgrounds as at most 8 bands, background-clip/origin, border-radius as row slices, CSS 2.1 appendix E order of block backgrounds, floats, inline content and positioned boxes, and ol start/reversed/value/type with alpha and roman markers. A second round adds rounded overflow clipping, rounded double/3D borders and shadows, letter-spacing, word-spacing, text-align justify and text-align-last, radial-gradient rings, and grid-area / padding-box percentage containing blocks. Kernel, rights and shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM, new font engine or margin collapsing. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Margin collapsing remains absent. Roadmap statuses and the complete non-done assertion stay unchanged. Subset, remaining gaps, line counts and measured results: docs/lot62_plan.md.

Etat Phase 3 (30 October 2026, lot 61). US-031 partial, phase3_complete=false. The same bounded guest engine adds last baselines (row flex, grid with row spans), nested flex/grid/table baseline export through a bounded probe, vertical-align:baseline for table cells and inline-block, grid line occurrences, named spans and area aliases, repeat(auto-fill/auto-fit) bounded to 1..8 tracks, a bounded subgrid on both axes, an explicit viewport with position:fixed, static positions and bounded GUI scroll, partial glyph clipping from kernel/gfx_font8.h and per-edge collapsed table borders (CSS 2.1 width, style, origin with col/colgroup and the table outer border, half-border content insets), dashed/dotted/double border painting, subgrid own gaps with parent content distribution and shared parent baselines, column flex and rowspan cell baselines, and bounded z-index and opacity stacking contexts with negative z below in-flow content (opacity 0 hides paint; partial opacity paints opaque). Kernel, rights and shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM, new font engine or margin collapsing. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Alpha blending, transform and margin collapsing remain absent. Roadmap statuses and the complete non-done assertion stay unchanged. Subset, remaining gaps, line counts and measured results: docs/lot61_plan.md.

Etat Phase 3 (29 October 2026, lot 60). US-031 partial, phase3_complete=false. The same bounded guest engine adds first-baseline alignment for row flex and single-row grid items, plus named grid lines/aliases and negative explicit-line indices on both axes. Measurement reuses the existing text formatter; all name/request tables are caller-owned and fixed. Kernel/rights/shared ABI/shell unchanged. No Chromium, WebKit, network loading, JavaScript VM or new font engine. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Roadmap statuses and the complete non-done assertion stay unchanged. Subset, remaining gaps, line counts and measured results: docs/lot60_plan.md.

Etat Phase 3 (29 October 2026, lot 59). US-031 stays partial, phase3_complete=false. The same bounded guest engine adds intrinsic width constraints and fit-content(length-percentage), intrinsic flex bases, anywhere/break-all text breaks, bounded relative right/bottom and atomic physical/logical insets. One shared measurement, layout and imgdec path; i386 caller document 554816 bytes under its 1 MiB cap. Kernel/rights/shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM or new font engine. US-059/060/063/074 unchanged; US-G19..US-G24 stay partial. Roadmap statuses and complete non-done list unchanged. Subset, remaining gaps and results: docs/lot59_plan.md.

Etat Phase 3 (29 October 2026, lot 58). US-031 stays partial, phase3_complete=false. The same bounded guest engine adds typed integer calc/min/max/clamp for dimensions, constraints, flex bases, gaps and positioned offsets; aspect-ratio; horizontal block/grid auto margins; horizontal LTR logical dimensions and spacing aliases. Measure/paint share the grid item width. Local images reuse one imgdec workspace and its existing ceilings. The caller-owned document has a compile-time 1 MiB cap (i386 actual 554176 bytes); no heap is added. Kernel/rights/shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM or new font engine. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Roadmap statuses and the exact complete non-done list are unchanged. Subset, limits and results: docs/lot58_plan.md.

Etat Phase 3 (29 October 2026, lot 57). US-031 stays partial, phase3_complete=false. The same bounded guest webeng adds grid minmax/capped intrinsic tracks, mixed repeat groups, dense and column placement, named areas and implicit track descriptors; explicit object-fit/position and natural image ratio sizing through the one imgdec; flex cross-axis auto margins; bounded combinator/attribute/structural CSS selectors and !important cascade. Kernel/rights/syscall ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM or new font engine. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Roadmap statuses and the exact complete non-done id list are unchanged. Detailed subset, limits and measured results: docs/lot57_plan.md.

Etat Phase 3 (28 octobre 2026, lot 56). US-031 remains partial, phase3_complete=false. The same guest engine now places position:absolute against the nearest positioned padding edge, flex row/column-reverse and wrap-reverse, order -8..8, main-axis auto margins, table rowspan 1..8 with two-axis border-spacing, white-space pre/pre-wrap/pre-line, clear, line-height, text-indent, inline-block, table vertical-align and absolute z-index. JavaScript, network loading, font loading, scrollbars, dense grid and named areas remain absent. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Details: docs/lot56_plan.md.

 Large guest layout increment: intrinsic sizes, flex packing/alignment, grid weighted/fixed/auto tracks and placements/spans, percentage heights, border-box, table colspan, word wrapping, clipping and visibility/hit tests. Full CSS, Chromium/WebKit, network loading, JavaScript VM and font loading remain absent. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Details: docs/lot55_plan.md.

Etat Phase 3 (28 octobre 2026, lot 54). US-031 stays partial, phase3_complete=false. Column basis/shrink, bounded px height limits, freezes and capped grow reuse the existing row solver. Percent bases need definite height. Full intrinsic sizing, full CSS, JavaScript, network and font loading remain absent. Other statuses unchanged; US-G19..US-G24 remain partial. See docs/lot54_plan.md.

Etat Phase 3 (28 octobre 2026, lot 53). US-031 remains partial, phase3_complete=false. Row flex-basis and weighted flex-shrink now resolve negative free space with minimum freezes in the existing guest engine. Column sizing, full intrinsic sizing, JavaScript, network loading and font loading remain absent. Other US statuses unchanged. See docs/lot53_plan.md.

Etat Phase 3 (28 octobre 2026, lot 52). US-031 stays **partial**. The same guest C engine now has flex-wrap and integer flex-grow, grid-template-rows (pixels or 1fr, 1..8 tracks), left/right floats, tables (1..8 columns, spans other than 1 refused), local images using imgdec with a bounded workspace and alt fallback, min/max widths, bounded relative offsets and list markers. `phase3_complete` remains false. No Chromium, no WebKit, no network loading, no JavaScript VM, no new font engine. See `docs/lot52_plan.md` for test results and precise limits. US-059, US-060, US-063 and US-074 unchanged; US-G19..US-G24 remain partial.

Etat Phase 3 (28 octobre 2026, lot 49). US-031 reste partiel, plus avance : `display:flex` (ligne en colonnes egales, ou `flex-direction:column` empile) et `display:grid` (`grid-template-columns: repeat(N, 1fr)`, N de 1 a 8, ligne par ligne, `gap`) dans `userspace/webeng.c`. Pas de flex-grow, pas de wrap, pas de `grid-template-rows`. Pas de machine JavaScript. `phase3_complete` reste false. Preuve : `test_flex_and_grid`.

Etat Phase 3 (17 octobre 2026, lot 7). US-039 : l'assainisseur tourne en tete du pipeline du moteur web (`sanitized N`, page hostile prouvee en QEMU) ; CSP analysee mais sans ressource externe a filtrer : reste partiel. US-038 inchange (origine `simule`). `phase3_complete` reste false.

Etat Phase 3 (17 octobre 2026, lot 6; detail dans `docs/ETAT_REEL.md`). US-031 livre comme moteur web minimal en C guest (`userspace/webeng.c` : analyse HTML, cascade CSS, mise en page bloc/ligne, liste d'affichage peinte dans le volet OS-UI `OS_FB_PANE_WEB`), sans JavaScript, sans images, sans flottants ni flex, police fixe 8x10, fichiers locaux seulement. US-043 livre (minimal) : `web-perf`. US-045 livre (minimal) : `web-dom`, `web-inspect`, `web-console`. US-040, US-041, US-042, US-044 appliques dans le pipeline du moteur (composants, `@media` pour 640x480, `var()`, audit a11y dans `web-console`). US-038 (origine `simule`) et US-039 (assainisseur hors pipeline) restent partiels. `phase3_complete` reste false (pas de chargement reseau dans le moteur, pas de script).

Etat Phase 3 (17 octobre 2026, lot 5; detail dans `docs/ETAT_REEL.md`). Partiels : US-038 (cache HTTP, origine `simule`), US-039 (CSP, assainisseur HTML), US-040 (media queries), US-041 (proprietes CSS personnalisees, themes), US-042 (composants `<template>`/`<slot>`, sans script), US-044 (audit d'accessibilite), dans `userspace/webrt.c` et les commandes OS-UI `web-*`. Non livres : US-031 (pas de moteur web), US-043, US-045. `phase3_complete` reste false.

Etat Phase 3 (14 octobre 2026; detail in `docs/ETAT_REEL.md`). Pull request #147 does not deliver US-031. `phase3_complete` stays false. Chromium and WebKit are not present.
- `browser-html-render` is a text-mode printer in `userspace/osui_runtime.c`. It parses a flat list of at most 32 tags (name, id, class, text) and prints headings, lists, links, buttons, inputs, and other text. `osui_css_apply_styles` is not a selector engine: the CSS text is ignored. h1 and b get font-weight 700, links are marked blue, buttons get a gray background and padding 4, and a node whose id is `app` gets margin 8 and padding 8 when the CSS pointer is non-NULL. No parent links, no layout boxes. Proof: `test_html_css_rendering`.
- `bigint_modexp` skips leading zero bits of the highest limb. That is the shared modular exponentiation primitive, not an RSA or TLS handshake change by itself. Proof: `test_bigint_modexp_leading_zeros`.
- The worker wire table in `kernel/net_wire.c` accepts a full wildcard listen and prefers a specific 4-tuple. The OS-UI `web-serve` pump in `kernel/net_llm_client.c` is a separate table and still drops other destination ports.
- Host unit-test coverage, measured 15 October 2026 by `make coverage`: 79.55% lines executed (24434/30716) across 143 source files, 572 `.gcda`. Flags: `--coverage`. Not guest-image coverage. Not part of `make test-all` or CI.

### Phase 4 - PromptMessage (US-046 à US-060)
- US-046 : Conception du langage PromptMessage
- US-047 : Développement du compilateur PromptMessage
- US-048 : Création de l'interpréteur PromptMessage
- US-049 : Implémentation du système de validation syntaxique
- US-050 : Développement de l'IDE PromptMessage intégré
- US-051 : Création du système de documentation automatique
- US-052 : Intégration du débogueur PromptMessage
- US-053 : Développement du gestionnaire de bibliothèques
- US-054 : Création du système de versioning de code
- US-055 : Implémentation du compilateur croisé multi-plateforme
- US-056 : Développement de l'optimiseur de code PromptMessage
- US-057 : Création du système de test automatisé PromptMessage
- US-058 : Intégration de l'IA d'assistance au développement
- US-059 : Développement du marketplace de PromptPrograms
- US-060 : Création du système de certification de code

### Phase 5 - P2P Network (US-061 à US-075)
- US-061 : Implémentation du protocole P2P MOHHDY
- US-062 : Développement du gestionnaire de découverte de pairs
- US-063 : Création du système de routage intelligent
- US-064 : Implémentation du protocole de consensus distribué
- US-065 : Développement du gestionnaire de réplication de données
- US-066 : Création du système de chiffrement P2P
- US-067 : Intégration du protocole gRPC optimisé
- US-068 : Développement du gestionnaire de bande passante
- US-069 : Création du système de tolérance aux pannes
- US-070 : Implémentation du gestionnaire de cache distribué
- US-071 : Développement du système de synchronisation P2P
- US-072 : Création du moniteur de santé réseau
- US-073 : Intégration du système de QoS adaptatif
- US-074 : Développement du gestionnaire de NAT traversal
- US-075 : Création du système d'analyse de trafic intelligent

Etat Phase 4 (28 octobre 2026, lot 49). US-055 reste partiel : `pm-cross FILE` reste le C99, `pm-cross FILE py` emet du Python 3 (meme sortie, budget de 20000 pas, memes chemins refuses). Pas de generateur de code natif. Preuve : `test_cross_compile_py_matches_vm`. US-058 reste partiel : `pm-assist` reste a regles (`engine=rules`) et signale un `end` manquant. Pas de modele. US-059 et US-060 inchanges (catalogue local, CA locale, cle de scellement par boot : simule, pas de TPM).

Etat Phase 5 (28 octobre 2026, lot 49). US-063 et US-074 inchanges. US-063 : vecteur de distances, au plus 3 sauts, reseau de laboratoire. US-074 : codec STUN RFC 5389 reel dans le lien ; le NAT et `p2p-punch` restent simules. Pas de NAT materiel.

Etat Phase 5 (9 November 2026, lot 85). US-068/US-073 stay partial. A probe ack that arrives after the loss timeout is no longer counted as a confirmed loss. While that loss is still outstanding the pacer runs at seven eighths. Still not a WAN and not cross traffic. Details: docs/lot85_plan.md.

Etat Phase 5 (9 November 2026, lot 84). US-068/US-073 stay partial. A probe the estimator declared lost after 2 s still yields a delivery-rate sample when the ack arrives (the peer guest may not have been scheduled yet). The three-guest QEMU check waits for 20 acks and a non-zero estimate. Not a WAN, and not cross traffic. Details: docs/lot84_plan.md.

Etat Phase 5 (31 octobre 2026, lot 66). US-069 et US-070 restent fermes, deux defauts corriges : le cache pouvait garder deux lignes pour une cle et perdait les lignes Raft a chaque pair tombe (LRU, expiration sans debordement, compteurs `evictions` `expired`) ; une partition guerie lance seule l'anti-entropie dans les deux sens (`heal_syncs`), prouve par `make qemu-p2p` 2c sans `p2p-sync`. US-068/US-073 restent partiels.

Etat Phase 5 (27 octobre 2026, lot 48). US-069 ferme : trois cycles crash/redemarrage (beta, gamma, beta) entre trois invites, cle ecrite pendant le crash recue a chaque fois. US-070 ferme : la cloture (fence) d'invalidation est repoussee a un pair qui revient apres une coupure ; il refuse le remplissage perime. US-075 ferme (statistique, pas d'apprentissage) : rapport automatique `p2p traffic alert peer X` par episode, deux emetteurs nommes, aucun sur les noeuds calmes. US-068/US-073 partiels : la fenetre adaptative recule sous un delai du hub (16 -> 10) et sous une perte, puis remonte a 16 ; pas de charge extreme ni de WAN. Preuve : `make qemu-p2p-phase5`.

Etat Phase 5 (17 octobre 2026, lot 9). US-067 ferme : appels gRPC (trames HTTP/2, sous-ensemble HPACK, protobuf) transportes dans les enregistrements applicatifs de la session TLS 1.2 entre deux invites (`grpc-tls-serve`, `grpc-tls-call`, AES-128-GCM), aucun gRPC en clair sur le fil ; preuve `make qemu-net-peer-tls-worker`. HPACK reste un sous-ensemble. US-063, US-068/US-073, US-069, US-070, US-074, US-075 restent partiels (reseau de laboratoire).

Etat Phase 4 et 5 (17 octobre 2026, lot 6; detail dans `docs/ETAT_REEL.md`). US-059/US-060 : la cle privee de la CA n'est plus stockee en clair, elle est scellee par le noyau (`SYS_KEY_SEAL`, AES-128-GCM lie au nom de la tache) ; simule : cle de scellement par boot (pas de TPM), la cle scellee ne survit pas au redemarrage ; CA et catalogue restent locaux, partiels. US-067 : appel gRPC unaire sur une vraie connexion TCP entre deux invites (`grpc-serve`, `grpc-call`, h2c en clair, un appel par connexion, sans controle de flux), `make qemu-grpc-guests` ; partiel au sens gRPC complet. US-068/US-073 : file de lissage au lieu de rejet, debits mesures (QEMU scenario 1b). US-070 : lignes de cache via le journal Raft (QEMU scenario 2b). US-075 : base par pair, anomalie attribuee a sa source, rafales sollicitees ignorees (QEMU scenario 1c) ; statistique, pas d'apprentissage. Ces trois restent partiels (reseau de laboratoire, pas de WAN).

Etat Phase 4 et 5 (17 octobre 2026, lot 5; detail dans `docs/ETAT_REEL.md`). US-055 partiel : `pm-cross` traduit le bytecode PMC1 en un programme C99 (une seule cible), compile et compare par le compilateur hote. US-058 partiel : `pm-assist` a regles, sans modele. US-059/US-060 partiels : liste de revocation locale `/etc/pm_ca.crl` (`pm-ca-revoke`), verification CA a la recuperation du catalogue local. US-067 partiel : appel gRPC unaire encode en trames HTTP/2 (sous-ensemble HPACK, protobuf) dans `userspace/grpcwire.c`, commande `grpc-wire` en memoire, pas de connexion TCP HTTP/2. US-068/US-073, US-070, US-075 inchanges dans ce lot.

Etat Phase 5 (17 octobre 2026, lot 7). US-067 : moteur de connexion HTTP/2 (plusieurs appels par connexion, flux impairs, fenetres de controle de flux connexion et flux, WINDOW_UPDATE, SETTINGS, PING, GOAWAY, RST_STREAM) ; `grpc-calls` enchaine 3 appels sur une connexion TCP avec une fenetre de 16 octets entre deux invites QEMU (`make qemu-grpc-guests`). Reste partiel : h2c en clair, HPACK partiel, pas de TLS.

Etat Phase 5 (17 octobre 2026, lot 4; detail dans `docs/ETAT_REEL.md` et `docs/p2p.md`). US-063 partiel, prouve en QEMU avec deux relais (`make qemu-p2p-mesh`, 4 invites, ligne alpha-beta-gamma-delta). US-069 partiel : crash d'un relais (processus QEMU tue), reroutage, redemarrage sous une nouvelle identite, reprise du slot (`rejoins`) et store repousse, en QEMU. US-074 partiel (n'est plus seulement simule) : vrai codec STUN RFC 5389 (Binding, XOR-MAPPED-ADDRESS, vecteur RFC 5769) dans le lien chiffre, classification `direct` / `endpoint_independent` / `endpoint_dependent` ; QEMU prouve `direct` entre invites ; le NAT reste simule (reecriture d'adresse sur le bus des tests unitaires) et le percage (`p2p-punch`) reste simule. Pas de NAT reel.

Etat Phase 5 (17 octobre 2026, lot 3; detail dans `docs/ETAT_REEL.md` et `docs/p2p.md`). Toujours partiels, plus avances : US-063 vecteur de distances, relais saut par saut jusqu'a 3 sauts (unitaire sur 4 noeuds; QEMU 3 invites = un relais). US-068/US-073 controleur adaptatif (RTT lisse, RTT minimum, coupe d'un quart sur delai, moitie sur perte), prouve en QEMU scenario 3. US-070 cache versionne, barrieres anti-ecriture perimee, invalidation acquittee et re-emise, QEMU scenario 4. US-075 base apprise par EWMA par type (pas de ML), anomalie classee `degraded`. US-069 inchange.

Etat Phase 5 (15 octobre 2026, lot 2; detail and limits in `docs/p2p.md` and `docs/ETAT_REEL.md`). US-064 ferme pour le journal Raft du guest. Pas Paxos. US-068, US-069, US-070, US-073 et US-075 avancent et restent partiels.
- Fait (preuve QEMU trois invites `make qemu-p2p` + unitaires) : US-061 protocole, US-062 decouverte, US-065 replication (LWW), US-066 chiffrement (X25519 + AES-128-GCM par paire, cle de reseau, anti-rejeu ; hub verifie l'absence de clair), US-071 synchronisation (anti-entropie apres partition), US-072 moniteur de sante (RTT, vu, erreurs, pannes).
- US-064 : InstallSnapshot pour un suiveur derriere le snapshot, lease de leader 10 s renouvele par un heartbeat qui joint un pair, pre-vote, fenetre physique 16, compaction (`p2p-raft-compact`). Scenario QEMU 2 : coupure reelle du hub (`cut_pair`), pas `p2p-block`, pas `set_link`, pas d'Internet public. Scenario 2b : gamma installe le snapshot d'index 2 puis commit l'index 3. Terme et vote restent dans le trailer du blob p2pkv. Preuve : `make qemu-p2p` (183 s) et `test_raft_snapshot_installs_for_a_lagging_follower`.
- US-067 : RPC type sur le canal chiffre (identifiant de requete, type, code de statut, echeance). Ce n'est pas gRPC HTTP/2.
- US-074 : toujours simule (STUN virtuel, full cone, punch). Pas de NAT reel.
- Partiel : US-063 routage (un relais choisi via les voisins, QEMU). US-069 tolerance aux pannes (coupure hub du scenario 2, detection, relais, resync ; pas un systeme complet). US-070 cache distribue (`p2p_cache_invalidate` envoie `P2P_I_CACHE_INV`, lecture distante deja en QEMU ; pas un cache coherent). US-068 bande passante et US-073 QoS (fenetre qui demarre a 16, moitiee sur perte d'append, +1 sur succes ; les trames de controle ne sont pas capees ; preuve unitaire ; pas un controleur adaptatif complet). US-075 analyse de trafic (regle fixe `congestion` si `loss_count` > 0, plus les regles deja en QEMU ; pas d'apprentissage).

### Phase 6 - Multi-Platform (US-076 à US-090)
- US-076 : Adaptation du noyau pour architecture ARM
- US-077 : Développement de l'interface mobile native
- US-078 : Création du gestionnaire de capteurs mobiles
- US-079 : Implémentation du système de gestes tactiles
- US-080 : Développement de l'adaptation d'écran automatique
- US-081 : Création du gestionnaire d'énergie intelligent
- US-082 : Intégration des notifications push distribuées
- US-083 : Développement du système de synchronisation multi-appareils
- US-084 : Création de l'interface de continuité cross-platform
- US-085 : Implémentation du gestionnaire de périphériques universels
- US-086 : Développement du système d'émulation legacy
- US-087 : Création du gestionnaire de compatibilité applications
- US-088 : Intégration du système de migration de données
- US-089 : Développement de l'interface d'administration unifiée
- US-090 : Création du système de déploiement automatisé

Etat Phase 6 (9 November 2026, lot 85). US-076 stays partial: the ARM boot self-test checks the composed letter U+1EA0 and the base-letter fallback. US-080 stays partial: those EDID facts are copied into SYS_DISPLAY_INFO (digital, gamma, refresh, first standard timing, established count, range, name). The read is still the boot-time VGA block. The kernel does not drive DDC/I2C. US-081 stays partial: idle time halves the refresh and a non-zero pace cap; the battery line still says simule. US-078 stays simule.

Etat Phase 6 (9 November 2026, lot 84). US-076 stays partial: the ARM boot self-test compiles userspace/p2p_bwe.c unchanged and checks the late-ack sample (128 B/s). US-080 and US-081 unchanged. US-078 stays simule (no sensor hardware).

Etat Phase 6 (17 octobre 2026, lot 9). US-083 ferme : `devsync-pull` entre deux invites par le canal P2P scelle (vecteur de versions, delta, dernier ecrivain gagne, empreintes egales, rien en clair ; `make qemu-p2p` scenario 1b). US-077 ferme : `mobile-ui` tape dans le bureau OS-UI VBE peint l'ecran du telephone par la liste d'affichage du volet web, verifie pixel par pixel (`test_mobile_ui`, `make qemu-osui-gui`) ; entree tactile simule. US-076, US-080, US-081 partiels ; US-078 simule.

Etat Phase 6 (17 octobre 2026, lot 8). US-076 partiel : noyau de base ARMv7-A (`arch/arm`, QEMU `-M virt` cortex-a15) avec MMU (section noyau PL1 seule), GIC, minuterie generique, taches en mode USR par SVC, preemption, IPC `kernel/ipc.c` et `kernel/sha256.c` compiles tels quels ; pilotes, FS, IA, shell et OS-UI non portes ; job CI isole `arm-port` (`make qemu-arm-boot`). US-077 partiel : coquille mobile du guest (`mobile_ui.c`, commande `mobile-ui`) : disposition telephone/tablette, cibles tactiles >= 48 px, navigation, gestes, modele de pixels hache ; pas de materiel tactile (entree simule), pas affichee sur l'ecran VBE. US-083 partiel : synchronisation multi-appareils (`devsync.c`) : carte LWW (horloge de Lamport, departage par appareil, pierres tombales), vecteurs de version, deltas texte verifies par FNV ; trois appareils dans un meme invite (simule), transport entre invites non branche.

Etat Phase 6 (17 octobre 2026, lot 7; inventaire dans `docs/lot7_inventory.md`). US-086 livre (sous-ensemble 8086) : interpreteur reel de programmes .COM (`legacy-emul`, `dosemu.c`), le stub `ok_simulated` est retire. US-078 marque simule (`sensor-read` le dit). US-081 : profils reels, pas de batterie (`battery none`). Ouverts : US-076, US-077, US-083.

Etat Phase 6 (10 octobre 2026, socle i386 ; detail dans `docs/platform.md`, preuve `make qemu-platform`) :
- Fait (sur cette plate-forme) : US-087 compatibilite applicative (ELF), US-088 migration de donnees (ramfs, archive verifiee), US-090 deploiement automatise (manifeste local, retour arriere).
- Partiel : US-076 (socle HAL i386 seulement, aucun portage ARM), US-079 gestes (classifieur, pas de peripherique tactile), US-080 adaptation d'ecran (calcul, OS-UI non re-agence), US-081 energie (profils et choix auto, politique non appliquee, pas de batterie), US-082 notifications (file locale), US-085 peripheriques (registre a partir des sondes existantes), US-089 administration (vue agregee).
- Non livre : US-077 interface mobile, US-078 capteurs, US-083 synchronisation multi-appareils (voir P2P #117), US-084 continuite, US-086 emulation legacy.

### Phase 7 - Collaborative (US-091 à US-105)
- US-091 : Implémentation du système de points MOHHDY
- US-092 : Développement du gestionnaire de ressources partagées
- US-093 : Création du système d'authentification distribuée
- US-094 : Implémentation du marketplace de ressources
- US-095 : Développement du système de réputation utilisateur
- US-096 : Création du gestionnaire de tâches distribuées
- US-097 : Intégration du système de paiement décentralisé
- US-098 : Développement du système d'audit transparent
- US-099 : Création du gestionnaire de contrats intelligents
- US-100 : Implémentation du système de gouvernance communautaire
- US-101 : Développement du système de résolution de conflits
- US-102 : Création du gestionnaire de données personnelles
- US-103 : Intégration du système de confidentialité avancée
- US-104 : Développement du système de conformité réglementaire
- US-105 : Création du système de support communautaire

Etat Phase 7 (17 octobre 2026, lot 9). US-099 ferme : langage de contrats MCL dans le registre (`collab-contract-deploy`, `collab-signoff`), evalue de facon deterministe sur chaque replique. US-104 ferme comme auto-controle verifie (six controles calcules, signatures reverifiees, effacement verifie, carte RGPD ; pas une certification). US-103 ferme : preuve Schnorr NIZK dans un groupe de 2048 bits a sous-groupe de 256 bits (`collab-zk-strong`, parametres de `scripts/gen_zk_group.py`, test a reponse connue), pas en temps constant. US-097 reste simule (aucun paiement reel).

Etat Phase 7 (17 octobre 2026, lot 8). US-103 partiel, plus fort : preuve a divulgation nulle de connaissance de Schnorr (non interactive, Fiat-Shamir SHA-256, liee au message, verification de sous-groupe) dans `collab.c` (`collab-zk-prove`) ; groupe de 62 bits de taille jouet (force simule). US-099 et US-104 inchanges (partiels).

Etat Phase 7 (17 octobre 2026, lot 7). Contrats sequestre avec arbitre, litiges tranches par l'arbitre ou la majorite des membres non impliques, encheres, plies a l'identique sur les 3 invites (`make qemu-collab`, 33 entrees, meme empreinte). US-094 et US-101 livres ; US-099 partiel (modeles fixes, pas de langage de contrat) ; US-103 partiel (engagement par hachage, pas de preuve a divulgation nulle) ; US-104 partiel (4 controles calcules) ; US-097 partiel (conversion simule, pas de paiement reel).

Etat Phase 7 (10 octobre 2026, PR #119 empilee sur #117 ; detail dans `docs/collab.md`, preuve `make qemu-collab`) :
- Fait : US-091 points, US-092 ressources partagees, US-095 reputation, US-096 taches distribuees, US-098 audit, US-100 gouvernance, US-102 donnees personnelles, US-105 support.
- Fait : US-093 authentification (cle de reseau et signatures Schnorr par noeud, #121).
- Partiel : US-094 marche (offres payees, sans recherche ni encheres), US-099 contrats (modeles fixes), US-101 conflits (re-verification deterministe), US-103 confidentialite (champs prives locaux, redaction), US-104 conformite (export et oubli seulement).
- Non livre : US-097 paiement reel (exclu).

### Phase 8 - Production (US-106 à US-120)
- US-106 : Optimisation des performances système globales
- US-107 : Développement du système de monitoring en production
- US-108 : Création du système de déploiement continu
- US-109 : Implémentation du système de rollback automatique
- US-110 : Développement du système de mise à l'échelle automatique
- US-111 : Création du système de sauvegarde et récupération
- US-112 : Intégration du système de sécurité en production
- US-113 : Développement du système d'analyse de logs avancée
- US-114 : Création du système d'alertes intelligentes
- US-115 : Implémentation du système de maintenance prédictive
- US-116 : Développement du système de support technique
- US-117 : Création du système de formation utilisateur
- US-118 : Intégration du système de feedback continu
- US-119 : Développement du système de métriques business
- US-120 : Création du système de roadmap évolutive

Etat Phase 8 (17 octobre 2026, lot 9). US-112 ferme : base de signatures hors ligne (integree ou fichier, motifs hexadecimaux et empreintes FNV, severites, `prod-sec-db`), sans flux CVE en ligne. US-115 ferme : regression logistique Q12 entrainee dans l'invite (`prod-maint-train`, verdict appris de `prod-maint-predict`). US-120 reste partiel (fichier d'etat tenu a la main).

Etat Phase 8 (17 octobre 2026, lot 8). US-120 partiel : `prod-roadmap` calcule l'avancement par phase depuis `/roadmap.txt` (initrd, une ligne par US), plus de texte fige ; le fichier est tenu a la main. US-112 et US-115 inchanges (partiels).

Etat Phase 8 (17 octobre 2026, lot 7). Sorties figees remplacees par du code invite reel et prouve en QEMU : US-112 partiel (audit ELF32 W^X/pile/entree et ligne de base taille+FNV, pas de base CVE), US-108 livre en local (`prod-cicd` : lint, compilation, tests, deploiement, verification d'un programme PromptMessage), US-106 (`prod-perf-tune` mesure), US-115 partiel (heuristique), US-116 (paquet texte verifie), US-119 (compteurs observes). US-120 partiel (feuille de route statique).

Etat Phase 8 (10 octobre 2026, PR #120 ; detail dans `docs/production.md`, preuve `make qemu-production`) :
- Fait : US-107 monitoring, US-109 retour arriere automatique, US-111 sauvegarde/restauration (RAM), US-113 analyse de journaux, US-118 retours.
- Partiel : US-106 (mesures seulement), US-108 (deploiement local), US-110 (decision seulement), US-112 (integrite de fichiers), US-114 (seuils), US-115 (tendance lineaire), US-116 (diagnostic), US-117 (lecons fixes), US-119 (compteurs de commandes), US-120 (resume statique).

## Estimation Globale

### Complexité par Phase
- **Phase 1 - Foundation** : 180 jours-homme
- **Phase 2 - AI Core** : 240 jours-homme
- **Phase 3 - Web Runtime** : 200 jours-homme
- **Phase 4 - PromptMessage** : 220 jours-homme
- **Phase 5 - P2P Network** : 260 jours-homme
- **Phase 6 - Multi-Platform** : 180 jours-homme
- **Phase 7 - Collaborative** : 200 jours-homme
- **Phase 8 - Production** : 160 jours-homme

**Total Estimé** : 1,640 jours-homme (~= 6.5 années avec une équipe de 10 développeurs)

### Ressources Recommandées
- **Architectes Système** : 2-3 experts
- **Développeurs IA** : 3-4 spécialistes
- **Développeurs Système** : 4-5 experts C/C++/Rust
- **Développeurs Web** : 3-4 experts JavaScript/WebAssembly
- **Ingénieurs Réseau** : 2-3 spécialistes P2P
- **Experts Sécurité** : 2 spécialistes
- **DevOps/Infrastructure** : 2-3 ingénieurs
- **UX/UI Designers** : 2-3 designers
- **Testeurs QA** : 3-4 testeurs
- **Product Managers** : 1-2 managers

## Prochaines Étapes

1. **Validation du Plan** : Révision et approbation du plan global
2. **Constitution de l'Équipe** : Recrutement des experts nécessaires
3. **Setup Infrastructure** : Mise en place de l'environnement de développement
4. **Démarrage Phase 1** : Lancement des premiers sprints de développement
5. **Itération Continue** : Développement agile avec feedback régulier

Ce document constitue la base du développement MOHHDY. Chaque User Story sera détaillée dans des documents séparés avec des spécifications techniques complètes.

## Feuille de route opérationnelle post-baseline — octobre 2026

Cette section traduit la vision historique ci-dessus en ordre d'implémentation concret. Elle ne marque aucune User Story comme livrée ; l'état livré reste celui de `docs/ETAT_REEL.md`.

### Baseline de départ

- Branche : `main`, commit `dcc248a`.
- `make all` : succès.
- `make test-all` : **678/678 réussis**, 0 échec, 0 ignoré.
- Répartition : 53 kernel, 4 userspace, 1 robustness.
- La couverture n'est pas mesurée ; les contrats QEMU doivent être relancés séparément.

### Ordre de réalisation

#### Étape 1 — Contrat IA local (priorité immédiate)

**But :** rendre explicite la différence entre complétion GPT-2, assistant instruction-tuned et fournisseur réseau.

**Critères d'acceptation :**

- `ai-runtime` expose le profil, le modèle, le contexte, la latence et la disponibilité réels.
- La sortie GPT-2 est présentée comme une complétion et non comme une réponse factuelle garantie.
- Les erreurs de modèle, de worker, de timeout et de réseau sont distinguées.
- Les tests couvrent le chemin worker Ring 3, le repli et la sélection de profil.

**Etat du lot du 7 octobre 2026 :** la commande `ai-runtime json` et sa sortie humaine sont livrees dans le shell du guest. Elles publient le profil FP32 ou GGUF, le modele, l'execution QEMU, les limites de contexte et de sortie, la nature de complétion et l'etat reseau. Le test QEMU GPT-2 et `make test-all` passent, avec **678/678** tests reussis. Restent a implementer dans cette meme etape le suivi precis de latence, les erreurs distinguees, le contrat assistant instruction-tuned et le contrat reseau complet.

**Etat du lot du 10 octobre 2026 :** livres dans le guest QEMU : latence mesuree de chaque appel GPT-2 (FP32 et GGUF 109/110, ticks 100 Hz), erreurs distinguees (`model-missing`, `model-failed`, `cancelled`, `no-worker`) et raison d'abandon du job relaye (`worker-lost`, `stalled`, `timeout`, `cancelled`), vivacite reelle du worker Ring 3 (battement par couche de transformeur, job declare bloque apres 15 s sans battement au lieu de 300 s), declaration explicite `assistant: not-available` (GPT-2 de base) et detail reseau (`nic`, `dhcp_lease`, `tls_entropy`, `x509_anchor`) dans `ai-runtime json`. Preuves : tests unitaires `test_ai_relay`, `test_gpt2_generate`, contrat QEMU `qemu-ai-worker` etendu (blocage detecte, annulation Echap). Restent : un vrai modele instruction-tuned et le contrat reseau de bout en bout vers un fournisseur.

#### Étape 2 — Parcours OS-UI IA réel

**But :** relier l'interface graphique à une session IA effectivement exécutée.

**Critères d'acceptation :**

- Le parcours `gui -> session IA -> worker -> réponse -> affichage` est démontré en QEMU.
- Le chat stub, une réponse générée, une erreur et l'absence de modèle sont visuellement distincts.
- Les sessions ont un historique borné, un statut, une annulation et une fin explicite.
- Un test QEMU de bout en bout couvre l'ouverture, la requête, la réponse et la fermeture.

**Etat du lot du 8 octobre 2026 :** le sous-parcours `chat ai ...` est livre dans le meme OS guest QEMU. Il appelle le syscall GPT-2 local, retourne la reponse dans le chat, conserve un historique borne, publie `idle/generating/ready/error` et distingue `gpt2_local` de `stub_echo` dans la scene VGA. Le contrat QEMU couvre une generation reelle et passe ; la suite complete reste a **678/678**. Restent ouverts dans cette etape : ouverture/fermeture GUI automatisee de bout en bout, annulation effective, affichage visuel distinct de l'erreur et de l'absence de modele, et gestion de fin explicite de session.

**Etat du lot du 10 octobre 2026 :** livres : annulation effective par la touche Echap (job relaye abandonne sans rejeu Ring 0, le worker s'arrete au battement suivant ; generation Ring 0 arretee au jeton suivant ; code -149), etats et libelles de scene distincts `no_model`/`gpt2_missing`, `error`/`gpt2_error`, `cancelled`/`gpt2_cancelled` avec la ligne `etat_ia=` sur la scene VGA, et fin explicite `session-end` (historique efface, chat refuse ensuite). Preuves : `test_osui_runtime` et contrat QEMU OS-UI (etat sans modele en CI, fin de session). Reste : ouverture/fermeture GUI automatisee de bout en bout.

**Etat du lot 2 du 10 octobre 2026 :** etape 2 close. Le contrat QEMU `qemu-osui-gui` ouvre le bureau VBE (`gui`), envoie `chat ai a` dans la GUI, attend la reponse (ou, sans poids GPT-2 empaquetes comme en CI, l'etat distinct `llm=gpt2_missing ai=no_model` dans l'instantane `OSUI-SNAP`, qui affichait auparavant `llm=stub_echo` en dur), termine la session (`session-end`, `ai=ended`), ferme (`console`) et verifie `gui_live=false` cote shell texte.

#### Étape 3 — Sessions et capacités agentiques bornées

**But :** donner à l'agent des actions utiles sans accès implicite illimité.

**Critères d'acceptation :**

- Les sessions peuvent être créées, restaurées, expirées et nettoyées.
- Les capacités de lecture VFS, recherche et commandes allowlistées sont accordées par scope.
- Toute mutation exige une confirmation et toute opération est révocable et traçable.
- Les tests couvrent succès, refus, expiration, worker disparu et capacité insuffisante.

**Etat du lot 2 du 10 octobre 2026 :** livres dans OS-UI Ring 3 (guest QEMU) : expiration des sessions inactives (`session-ttl <s>`, statut `expired`, mutation en attente abandonnee, historique garde), `session-restore <id>` (seulement une session expiree ; une session terminee par `session-end` n'est pas restaurable), `session-cleanup` (libere les sessions fermees), confirmation explicite de toute mutation (`mcp-invoice` rend un jeton `cNNNN`, `confirm`/`deny`, jeton a usage unique, capacite reverifiee a la confirmation donc une revocation entre-temps refuse), mutation revocable (`mcp-invoice-void`), et journal (`admin-status`) de chaque expiration, restauration, nettoyage, refus et annulation. Preuves : `test_osui_runtime` (cycle de vie, confirmation/refus/revocation/expiration) et contrat QEMU OS-UI (confirm/deny/void, expiration reelle a 2 s, restauration avec historique, nettoyage). Complements du meme lot : lecture VFS accordee par scope (`grant fs.read:<prefixe>`, aucune lecture sans scope, scope verifie aussi via l'agent), commandes de l'agent allowlistees et en lecture seule (`agent-run <commande>` sous la capacite `agent.run` : os-status, session-status, fs-list, fs-read, gui-status, stage ; toute mutation refusee `command_not_allowlisted`), et etat distinct quand le worker IA disparait (`ai_status=worker_lost`, `llm=gpt2_no_worker`, ligne `etat_ia=worker IA perdu` sur la scene, session gardee ouverte, nouvel essai possible). Preuves : `test_osui_runtime` (scopes, agent-run, worker perdu) et contrat QEMU OS-UI (scope refuse puis accorde, agent-run accorde/refuse). Lot 3 : le worker perdu est prouve en QEMU depuis OS-UI (worker affame puis tue : `ai_status=ready worker=stalled fallback=ring0`, puis service direct Ring 0) ; l'etat sans aucune reponse (`worker_lost`) reste prouve en test unitaire, le repli Ring 0 repondant toujours en QEMU quand le modele est present.

#### Étape 4 — Fournisseur réseau et repli local

**But :** passer des pairs QEMU locaux à un contrat réseau robuste sans confondre la preuve de test avec Internet public.

**Critères d'acceptation :**

- Les secrets ne sont jamais intégrés à l'image.
- TLS, requête, streaming, fermeture, timeout et erreurs sont testés séparément.
- Le repli local est explicite et observable.
- La documentation conserve la distinction entre pair QEMU, hôte réel et Internet public.

**Etat du lot 3 du 10 octobre 2026 :** partiel. Livre : aucun secret dans les images (`make secrets-check` en CI), fournisseur OS-UI `peer` (pair QEMU local via le networker, pas d'Internet public) avec repli local explicite et observable dans chaque reponse (`provider=peer fallback=local reason=no_net_worker|no_nic|no_dhcp_lease|no_trust_anchor|peer_request_not_wired`). TLS, requete, streaming, fermeture et erreurs sont testes separement par les contrats shell `qemu-ne2k-tls-*` et `qemu-net-peer-tls-worker`. Lot 4 : OS-UI envoie la requete au pair QEMU lui-meme (echange borne, session TLS rearmee, une raison de repli par etape) et le timeout est un contrat distinct (`qemu-osui-peer` : pair arrete, `reason=response_timeout`). Critere d'acceptation de l'etape 4 tenu pour le pair QEMU ; hote reel et Internet public : hors perimetre.

#### Étape 5 — Web Runtime après stabilisation de l'IA

**But :** fournir une supervision et une console web contrôlées avant toute prétention de navigateur-OS.

**Critères d'acceptation :**

- Une API locale contrôlée expose le statut et les sessions autorisées.
- Le VFS et la console IA web respectent les mêmes capacités que le guest.
- Les routes, erreurs, authentification et limites de ressources sont testées.
- `phase3_complete=false` reste inchangé tant qu'un moteur navigateur réel n'est pas livré ; Chromium/WebKit n'est pas déclaré présent par anticipation.

**Etat du lot 3 du 10 octobre 2026 :** API locale controlee livree dans OS-UI Ring 3 (guest QEMU, sans socket ni moteur navigateur) : `/status` public, `/sessions` limite a la session du jeton, `/vfs/<chemin>` sous les memes scopes `fs.read:` que la console, `/ai/chat` par le meme chemin de chat ; jeton `api-token` sous `web.api`, `api-revoke` ; erreurs 400/401/403/404/405/413/429 testees (unitaire et QEMU). Lot 4 : route `/supervision` (workers IA et reseau, NIC, journal) sous `admin.observe`. Lot 5 : API et console servies sur le reseau en HTTP/1.0 via le networker Ring 3 (`web-serve`, `SYS_PEER_DATA`), contrat QEMU `qemu-osui-web` (client HTTP hote, pas d'Internet). Lot 6 : HTTPS (TLS 1.2, certificat de test), 4 connexions concurrentes, `web-serve` en arriere-plan (console utilisable), 1 Kio par appel ; contrat `qemu-osui-web` etendu. Reste : moteur de rendu, retransmission TCP cote invite, certificat de confiance ; `phase3_complete=false` inchange.

#### Phase 4 - PromptMessage (ouverte le 10 octobre 2026)

**Etat US-050 du 17 octobre 2026 (lot 4) :** toujours partiel, plus avance. L'IDE plein ecran colore la syntaxe PromptMessage (mots-cles, chaines, nombres, commentaires ; scene version 3 avec classes par caractere dessinees par `kernel/gfx_desktop.c`), complete le mot sous le curseur avec Tab (mots-cles et mots du tampon, prefixe commun puis liste des candidats) et affiche la sortie du programme de `ESC r` dans un volet (16 lignes gardees, 4 visibles, `ESC o` bascule). Preuves : `test_osui_ide`, `test_gui_pm_ide_fullscreen`, `make qemu-osui-gui`. Manquent : debogueur, completion semantique, annulation.

**Etat US-050 du 17 octobre 2026 (lot 3) :** toujours partiel, plus avance. `pm-ide FICHIER` tape dans le bureau OS-UI (`gui`) ouvre un editeur plein ecran (`userspace/osui_ide.c`, volet `OS_FB_PANE_IDE` dessine par `kernel/gfx_desktop.c`) : 96 lignes de 72 colonnes, fleches, defilement, ESC puis `w` sauver, `c` controler, `r` executer, `q` quitter (refuse si non sauve), `Q` abandonner. Preuves : `test_osui_ide`, `test_gui_pm_ide_fullscreen`, `make qemu-osui-gui`. Manquent : coloration, completion, debogueur integre, sortie du programme dans l'editeur. Dans la console texte, `pm-ide` reste l'editeur de lignes. US-059 et US-060 inchanges.

**Etat du lot phase 4 du 10 octobre 2026 :** livres dans le shell guest QEMU (C, Ring 3), voir `docs/promptmessage.md` : US-046 langage (grammaire a mots fixes, exemples de la synthese executables), US-047 compilateur (bytecode, image PMC1 avec somme de controle), US-048 interpreteur (VM bornee, `pm-run`, `pm`, declencheurs `pm-say`), US-049 validation syntaxique (ligne et colonne), US-050 editeur de lignes integre `pm-edit` (partiel : pas d'IDE plein ecran), US-051 documentation automatique `pm-doc`, US-052 debogueur (`pm-debug` trace et point d'arret, `pm-disasm`), US-053 bibliotheques (`use`, un niveau), US-054 versions (`pm-version`, `pm-versions`, 9 instantanes), US-056 optimiseur (repli de constantes), US-057 tests automatises (`expect`, `pm-test`), US-059 partiel (catalogue local `pm-catalog`/`pm-install`, pas de marketplace reseau), US-060 partiel (`pm-certify`/`pm-verify` : enregistrement local, somme FNV-1a et tests passes, pas une signature). Non livres : US-055 compilateur croise, US-058 assistance IA (pas de modele instruit hors ligne). Preuves : `test_promptmessage` et `make qemu-promptmessage` en CI. Depuis le lot de consolidation #121 : US-060 ajoute un fichier `.sig` (signature Schnorr de la cle du noeud, verifiee par `pm-verify`), sans autorite de certification. Pull request #147 ne ferme pas US-050, US-059 ni US-060 : `pm-ide` reste l'editeur de lignes (`pm-edit`, avec `.l`, `.c` et `.r`), pas un IDE plein ecran ; `pm-catalog-search` et `pm-catalog-fetch` restent un filtre et une copie du catalogue local `/pm`, pas un marketplace reseau ; `pm-ca-init`, `pm-ca-sign` et `pm-ca-verify` posent une chaine Schnorr locale (`/etc/pm_ca.pub`, cle privee en clair), pas une autorite publique. US-055 et US-058 restent non livres. Lot 1 (US-001, US-064) n'est pas livre : IDENTIFY ATA et le PIO FAT de repli restent en Ring 0 ; le journal Raft reste a 8 entrees, sans pre-vote ni compaction, et la preuve de partition est `p2p-block` (chute de trames), pas une coupure NIC.

### Règle de progression

Une étape ne passe à l'état livré qu'après implémentation, test ciblé, test de régression (`make test-all`) et mise à jour de `docs/ETAT_REEL.md`. Les compteurs historiques de ce document sont conservés pour la traçabilité ; le compteur vivant de la baseline courante est **766/766**.


### Statut phases 6 a 8 (lot 49, US-120)

Source : `initrd_content/roadmap.txt` (lu par `prod-roadmap`). `make roadmap-check` compare chaque ligne ci-dessous a ce fichier ; une divergence fait echouer la CI.

| US | Phase | Note | Statut |
|---|---|---|---|
| US-076 | 6 | armv7-core-qemu-virt | partial |
| US-077 | 6 | mobile-shell-on-vbe-input-simule | done |
| US-078 | 6 | no-sensor-hardware | simule |
| US-079 | 6 | gesture-classifiers | done |
| US-080 | 6 | layout-computed | partial |
| US-081 | 6 | profiles-no-battery | partial |
| US-082 | 6 | local-notifications | done |
| US-083 | 6 | devsync-two-guests-sealed-p2p | done |
| US-084 | 6 | continuity-record | done |
| US-085 | 6 | device-registry | done |
| US-086 | 6 | dos-com-interpreter | done |
| US-087 | 6 | elf-check | done |
| US-088 | 6 | migration-archive | done |
| US-089 | 6 | admin-view | done |
| US-090 | 6 | local-deploy-rollback | done |
| US-091 | 7 | points-ledger | done |
| US-092 | 7 | shared-resources | done |
| US-093 | 7 | signed-identity | done |
| US-094 | 7 | auctions | done |
| US-095 | 7 | reputation | done |
| US-096 | 7 | distributed-tasks | done |
| US-097 | 7 | no-real-payment | simule |
| US-098 | 7 | audit-chain | done |
| US-099 | 7 | contract-language-mcl | done |
| US-100 | 7 | governance-votes | done |
| US-101 | 7 | disputes | done |
| US-102 | 7 | support-tickets | done |
| US-103 | 7 | schnorr-nizk-2048-256 | done |
| US-104 | 7 | verified-self-check-not-certification | done |
| US-105 | 7 | profile-forget | done |
| US-106 | 8 | perf-tuning | done |
| US-107 | 8 | perf-monitor | done |
| US-108 | 8 | cicd-pipeline | done |
| US-109 | 8 | backups | done |
| US-110 | 8 | autoscale-real-tasks | done |
| US-111 | 8 | logs | done |
| US-112 | 8 | offline-signature-db | done |
| US-113 | 8 | alerts | done |
| US-114 | 8 | learned-thresholds | done |
| US-115 | 8 | learned-logistic-model | done |
| US-116 | 8 | support-bundle | done |
| US-117 | 8 | integrity | done |
| US-118 | 8 | diagnostics | done |
| US-119 | 8 | business-metrics | done |
| US-120 | 8 | roadmap-from-status-file-checked-against-us-master-lot49 | done |

### Piste GUI parity (UX5, 25 octobre 2026)

Les fonctionnalites du terminal arrivent dans le bureau graphique sans
dupliquer le code : chaque fenetre execute les vraies commandes du shell
(meme tache, memes droits noyau). Detail par famille : `docs/GUI_PARITY.md`.
Statuts comptes par `prod-roadmap` (phase 9 de `/roadmap.txt`). Ces US
completent le backlog ; elles n'en retirent aucune.

| US | Besoin | Statut |
|---|---|---|
| US-G01 | Tool windows run any shell registry command (kernel rights, terminal-only commands refused) | done |
| US-G02 | Editor: lines on the user heap, grid follows the window | done (Lot 46 PR B: Save As of a 64 KiB file, byte exact on the disk and after a cold reboot, 64 KiB + 1 refused with the error shown, `make qemu-gui-bigsave`; lines up to 256 columns since Lot 45. On a disk without room after the FAT16 volume the store stays at 30 KiB per file) |
| US-G03 | Viewer draws images as pixels | done (Lot 49: progressive Huffman JPEG SOF2, spectral selection and successive approximation, same gray/YCbCr and sampling limits, caller-owned coefficient scratch; arithmetic SOF9 still refused. Lot 47: JPEG baseline SOF0/SOF1, restart markers, PNG every bit depth 1/2/4/8/16 and Adam7, shared imgdec for `img-info` and the viewer; Lot 45: PNM, BMP 24/32, zoom/fit/pan) |
| US-G04 | Network panel /net | done (Lot 47: shell command `net-if` (show, `static IP MASK GW`, `dhcp`) through the networker; changes allowed to the root shell only, checked by the kernel; /net entries 6 and 7, change armed by a first Enter; `qemu-osui-web`: TCP served on the static address and again after the return to DHCP, a spawned program refused) |
| US-G05 | Storage panel /disk | done (Lot 46: ata, mounts, persist status and save, ls, stat, mkdir, fat16-list; every entry in `qemu-gui-panels`) |
| US-G06 | Services and drivers panel /services | done (Lot 46: driver-restart of the fixed Ring 3 drivers; supervised respawn of pcidriver (Lot 45) and atadriver with a new pid, networker restarted by the shell with a new pid, each service used after the restart in `qemu-gui-parity`; every entry in `qemu-gui-panels`) |
| US-G07 | Logs panel /logs | done (Lot 46: every entry in `qemu-gui-panels`, notify-push / notify-ack added) |
| US-G08 | Collab ledger panel /ledger | done (forms for offer, vote, escrow create, release/refund/dispute: shell grammar, second Enter, unit tested; QEMU proof of the offer form since Lot 45) |
| US-G09 | Production / CI panel /ci (the /prod name is the existing production pane) | done (Lot 46: every entry in `qemu-gui-panels`; deploy-verify takes its manifest, deploy-make and prod-backup added) |
| US-G10 | Security / CA panel /security | done (Lot 46: every entry in `qemu-gui-panels`, init, sign, verify, revoke; the CA itself stays a local Schnorr CA, no X.509) |
| US-G11 | Web devtools panel /devtools | done (Lot 46: every entry in `qemu-gui-panels`, web-inspect and web-a11y added) |
| US-G12 | File search /search and `grep -r` | done (whole files up to 1 MiB through the shell heap since Lot 45, pages of 64 hits: `grep -r MOTIF [REP] [PAGE]`) |
| US-G13 | Notes and archives panel /notes | done (Lot 46: every entry in `qemu-gui-panels`, migrate-import added) |
| US-G14 | Generic command window /cmd | done |
| US-G15 | Window-sized grid for every app | done (Lot 45: tool windows and file explorer follow the grid, text rewraps; Lot 46: output already shown rewraps at resize, explorer name column widens; test_osui_tools, test_osui_files, qemu-gui-ux5) |
| US-G16 | Large persistent saves (overlay node 384 bytes) | done (Lot 46 PR B: overlay image v4 over LBA 0-63 and a 128-sector extension placed after the FAT16 volume and the journals (LBA 4225-4352 on the fixture), enabled by atadriver only when IDENTIFY reports enough sectors; 96 KiB store, 64 KiB per file; v1/v2/v3 images still load; `test_overlay`, `test_ata_job`, `make qemu-gui-bigsave` checks that LBA 64-4221 are byte identical) |
| US-G17 | Panels for vfs, task, session, mcp, media, grpc | done (Lot 44: /vfs /sessions /mcp /media /grpc /pwa /devsync /sysadmin /api on the registry, checked against it in test-all; qemu-gui-parity runs the first entry of /vfs /sessions /mcp /media /pwa /sysadmin /api; /grpc and /devsync run with an argument in QEMU since Lot 45; media is simule) |
| US-G18 | `/help` in the desktop chat | done (Lot 45: Aide window, slash programs from the dispatch table, terminal help; qemu-gui-parity) |
| US-G19 | PromptMessage tools in a desktop panel | done (Lot 65: `/pm` runs every pm-* command of the registry through the shell; pm-edit and pm-ide are the line editor, terminal-only; QEMU runs pm-version and pm-run from the panel) |
| US-G20 | Process commands in a desktop panel | done (Lot 65: `/proc` runs every task-* command plus kill, kill-children and children; state changes need a second Enter; wait, wait-result and wait-any-result block until a child exits and stay on `/cmd`; QEMU runs task-summary and task-events-notify) |
| US-G21 | P2P mesh reports in a desktop panel | done (Lot 65: `/mesh` runs every p2p-* command except the p2p-chat keyboard loop; `make qemu-gui-mesh` brings a live node up, reads stats/peers/health/qos/kv, writes and reads a key and brings it down, all from the panel) |
| US-G22 | Child result commands in a desktop panel | done (Lot 65: `/child` runs every child-* command; children is in `/proc`; clear and forget need a second Enter) |
| US-G23 | Deploy and rollback in a desktop panel | done (Lot 66: `make qemu-gui-parity` drives deploy-apply, deploy-verify, a refused apply that changes nothing, prod-rollback after a healthy deploy and prod-restore of a named backup from `/release`, each mutation armed by a second Enter, the files read back in `/cmd`; deploy-verify now takes its manifest) |
| US-G24 | Collab keys in a desktop panel | done (Lot 65: `/keys` runs every collab-* command not in `/ledger`, except the collab-forge attack hook of the tests, which stays on `/cmd`; `make qemu-gui-mesh` joins the ledger, posts and computes a task and opens an auction on a live node from the panel) |

Preuves : `test_osui_parity`, `test_osui_gui`, `test_fsops`,
`test_osui_editor`, `test_gfx_desktop`, `make qemu-gui-ux5`,
`make qemu-gui-parity` (CI, job gui-parity).
Lot 46 (PR A, `docs/lot46_plan.md`): `test_out_capture`, `make
qemu-gui-panels` (CI, job gui-panels: every entry of eight panels), output
of spawned programs and atadriver / networker restart in `make
qemu-gui-parity`, rewrap at resize in `make qemu-gui-ux5`. Still partial:
US-G02, US-G03, US-G04, US-G16 (reasons in the table).
Lot 46 PR B-D (same branch): US-G02 and US-G16 done (`make
qemu-gui-bigsave`, CI job gui-panels); phase 9 done 16 partial 2 (88%).
Still partial: US-G03 (no JPEG, no interlaced or 16-bit PNG: not started)
and US-G04 (no interface configuration command in the shell: not started).
Lot 47 (`docs/lot47_plan.md`): US-G03 and US-G04 done; phase 9 done 18
partial 0 (100%). `/roadmap.txt` is checked against this table by
`make roadmap-check` (CI).
Lot 49: US-G03 still done, progressive Huffman JPEG added (SOF2). The
status does not change, so the prod-roadmap phase 9 count stays done 18
partial 0.
Lot 50 (`docs/lot50_plan.md`): US-G19, US-G20 and US-G21 are partial.
Phase 9 is done 18 partial 3 (85%). The desktop does not gain a second
shell: `/pm`, `/proc` and `/mesh` are menus of commands that already
exist. US-059, US-060, US-063 and US-074 are not advanced. US-G03 stays
done; the parity test now expects SOF2 to decode, and the explorer
treats `.jpg` as an image.
Lot 66 (`docs/lot66_plan.md`): US-G23 done, phase 9 done 24 partial 0
(100%).
Lot 51 (`docs/lot51_plan.md`): US-G22, US-G23 and US-G24 are partial.
Phase 9 is done 18 partial 6 (75%, 18*100/24). `/child`, `/release`
and `/keys` are menus. `/p2p`, `/prod`, `/collab` and `/ci` are unchanged.
US-001: ATA IDENTIFY and the FAT PIO fallback were already out of Ring 0
on both images since Lot 2 (`make strict-image-check`); the supervised
restart after a crash is re-proved with the v4 layout (`make
qemu-ata-driver`: kill, mid-job #GP, respawn, reboot). US-064: new QEMU
scenario 2c in `make qemu-p2p` (the leader itself is partitioned,
re-election at a higher term, step down after the heal).
Scenario 2b also cuts gamma alone past the lease: its pre-vote gets no
majority, its term stays and the leader keeps its term after the heal.
These runs found three Raft bugs, fixed in `userspace/p2p.c` with unit
tests that fail without the fix: follower commit = min(leaderCommit,
matched index); pre-candidates grant each other; leader resends paced
per peer. TCP ports: `qemu-osui-web` also serves on port 9137. Editor:
a refused Save As restores the previous name.

## Regles obligatoires du backlog

Ces regles completent toutes les phases et toutes les User Stories du document :

1. Toutes les User Stories US-001 a US-120 restent a implementer. Aucune User Story et aucune fonctionnalite demandee n'est annulee.
2. Toutes les implementations doivent fonctionner dans le meme systeme d'exploitation MOHHDY lance dans QEMU.
3. Il n'y aura pas d'application parallele, de prototype detache, de second code source ou de service qui remplace le guest MOHHDY.
4. Le noyau, Ring 3, l'OS-UI, l'IA locale, l'IA reseau, le stockage, le Web Runtime, PromptMessage, le reseau P2P, le multi-plateforme, la collaboration et la production doivent etre integres progressivement dans le meme code et le meme systeme.
5. Une fonctionnalite est livree uniquement lorsqu'elle est implementee dans le guest, utilisable depuis MOHHDY dans QEMU et couverte par un test reproductible.
6. Une limite technique ou une etape non terminee est un travail restant. Elle ne constitue jamais une annulation du besoin.
7. Le Web Runtime et toute interface web future sont des composants de MOHHDY executes dans QEMU. Ils ne sont pas un produit independant.

La feuille de route operationnelle doit etre l'ordre de construction de l'ensemble des phases, et non une selection qui reduit le perimetre historique. Les priorites indiquent l'ordre de travail, mais elles ne suppriment aucune User Story.
