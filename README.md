# xs3_change_region

Utilitaire minimal pour lecteur e-paper ESP32-S3 (X4 Classic = `x4c`,
X4 Pro = `x4pro`), deux fonctions seulement :

1. **Region** — lit et écrit la région du firmware dans NVS `hw_calib` / `region`
   (u8 : `0` non définie, `1` CN, `2` Global).
2. **OTA slot** — repointe `otadata` sur l'autre slot applicatif et redémarre.

Construit uniquement au-dessus du **FreeInk SDK** (MIT, vendorisé, commit
`e41f683`) : `EInkDisplay`, `InputManager`, `FreeInkUI`, `BoardConfig`,
`XteinkDetect`, `RecoveryBoot`. Voir `THIRD_PARTY_NOTICES.md`.

## Écrans

| Écran | Contenu |
|---|---|
| Menu | `Region` (valeur `hw_calib/region`) et `OTA slot` (slot cible + état) |
| Region | `0 unset` / `1 CN` / `2 Global`, valeur courante en sous-titre |
| OTA slot | offsets du slot courant et du slot cible, ou l'offset de la cible |

Touches : **Up/Down** *ou* **Left/Right** déplacent la sélection (les deux paires
sont acceptées : sur la X4C les quatre touches sous l'écran sont
left/right/confirm/back, et up/down sont les deux touches latérales), **Confirm**
agit, **Back** revient au menu (sans effet depuis le menu).

Au démarrage, deux combos distincts :

- **Back + Down** maintenus au démarrage : bascule vers **l'autre slot** puis
  redémarrage — exactement ce que propose l'écran OTA slot. Sans effet si
  l'autre slot ne contient pas d'image applicative valide. Ce combo n'existe que
  sur la build `x4c` : la X4 Pro n'a pas de touche Back (le profil laisse
  `back` non assigné, back/confirm viennent du tactile), donc il n'y a rien à
  maintenir sur cette build ;
- **Power + Up + Down** maintenus à la mise sous tension : mode download ROM de
  la puce, pour `esptool` — c'est le filet de sécurité matériel.

Les touches sont échantillonnées par une tâche de fond (`input.beginAsync()`) :
une pression pendant un rafraîchissement d'écran (0,3 à 2 s) n'est pas perdue.
Seule la première peinture est en rafraîchissement complet ; les suivantes sont
partielles (`RefreshHint::Fast`).

Pas de veille profonde, pas de gestion d'énergie : ce firmware sert une fois,
puis on rebascule d'un slot à l'autre. Étendre ça n'apporterait rien ici.

Comportements volontairement stricts :

- lecture : *absent*, *mauvais type NVS* et *erreur de lecture* sont distingués
  (un `absent` est normal, la première écriture crée la clé) ;
- écriture : `nvs_set_u8` + `nvs_commit` + relecture de vérification ; en cas
  d'échec, le message d'erreur reste affiché et rien n'est annoncé comme écrit ;
- les trois valeurs sont écrivables, `0` compris : `0` est l'état « non défini »
  du champ, pas un trou dans l'écran. Quand la clé est absente (ou hors 0..2), la
  cible s'initialise sur **`2` (Global)** : l'appareil concerné est une unité CN
  que l'on passe en Global, donc le cas courant est à un Confirm ;
- deux états voisins ne sont jamais confondus : clé **absente** → `not set`,
  clé présente à `0` → `0 (unset)`. Une valeur hors 0..2 s'affiche avec son
  numéro (`3 (unexpected)`), puisqu'aucune console ne permet de la lire ;
- après une écriture réussie, l'écran revient au menu, dont le sous-titre montre
  la nouvelle valeur ; en cas d'échec, l'écran Region reste affiché avec
  l'erreur ;
- bascule de slot : refusée si la partition cible ne contient pas d'image
  applicative valide (`esp_ota_get_partition_description`, y compris le controle
  du mot magique de la description), sinon le bootloader reboucle sans rien
  faire ;
- jamais de `nvs_flash_erase()` : cela effacerait la calibration constructeur.

## Avant de flasher

**Sans USB, `esptool` n'existe pas.** Toute cette section suppose un câble ; si
tu n'en as pas, passe directement à « Installation sans USB » plus bas, qui
n'utilise que la carte SD et le firmware actuellement fonctionnel.

Avec un câble (rien n'est écrit sur l'appareil) :

1. **Sauvegarde complète** — la seule chose qui rend une restauration possible :

```
esptool.py --chip esp32s3 read_flash 0 0x1000000 x4c-full-backup.bin
```

2. **Table de partitions réelle** (elle varie selon les lots : `app1` est tantôt
   à `0x650000`, tantôt à `0x7F0000`) :

```
esptool.py --chip esp32s3 read_flash 0x8000 0x1000 pt.bin
tools/partition_info.py pt.bin --image dist/x4c_change_region.bin
```

3. **Sécurité** — flash chiffré ou Secure Boot actif font refuser l'image :

```
espefuse.py summary | grep -iE 'secure_boot|flash_encryption'
```

Si l'un des deux est actif, **n'écris rien** : l'image n'est pas signée.

## Ce que cette image écrit — et ce qu'elle n'écrit jamais

C'est le seul point qui décide du risque, indépendamment de la voie d'installation.
L'image est une **image applicative ordinaire** : aucun chargeur, aucune table de
partitions, aucun effacement.

Écritures, exhaustivement :

| Moment | Écriture | Portée |
|---|---|---|
| Installation | le slot applicatif qui **ne tourne pas** | 0x10000–0xC8FFFF au plus |
| Installation | deux secteurs `otadata` | pointeur de boot, réversible |
| Écran Region, sur Confirm | `hw_calib/region` (`u8`) | une clé NVS |
| Écran OTA slot, sur Confirm | deux secteurs `otadata` | pointeur de boot |

Jamais : `0x0` (chargeur), `0x8000` (table de partitions), effacement NVS,
effacement de slot, écriture eFuse.

Deux conséquences :

- **le firmware d'origine reste intact** dans l'autre slot, donc un retour en
  arrière est une bascule `otadata`, pas un reflashage ;
- aucune écriture ne peut rendre la puce muette : même une image absurde ne
  touche pas au chargeur.

### Le seul scénario sans retour

L'image est valide et le chargeur la lance, mais elle se bloque **avant** d'avoir
dessiné quoi que ce soit, sur un appareil où le download série est verrouillé.

Trois garde-fous, dans cet ordre d'application :

1. le combo **Back + Down** est évalué **avant l'initialisation de l'écran** —
   donc avant toute lecture NVS, avant la sonde de dalle. S'il est atteint,
   bascule immédiate vers l'autre slot et redémarrage : **c'est le recours même
   si l'écran reste noir** (aucun retour visuel, l'appareil redémarre et
   réaffiche). Up est volontairement absent du combo : sur X4C c'est GPIO0, la
   broche de strapping, donc un appui maintenu au reset entre en mode download
   ROM et `setup()` ne s'exécute jamais ;
2. la région et les slots sont lus **avant** la première peinture, qui n'a donc
   lieu qu'une fois avec les vraies valeurs (peindre d'abord affichait le
   placeholder « unreadable » comme image de démarrage) ;
3. le slot n'est confirmé (`esp_ota_mark_app_valid_cancel_rollback()`) qu'après
   cette première peinture réussie. Si le chargeur a le rollback actif, un
   blocage avant l'affichage le fait revenir seul sur le slot précédent.

Ce troisième garde-fou est probablement **inopérant sur cet appareil** : la config
de rollback appartient au bootloader constructeur, que je ne peux pas lire
d'ici. L'appel est sans effet (retour `ESP_ERR_INVALID_STATE`, aucune écriture)
quand le rollback est désactivé, donc il ne coûte rien — mais ne comptez pas sur
lui seul.

Le combo vise `esp_ota_get_next_update_partition()`, c'est-à-dire l'autre slot
quel qu'il soit — pas un offset figé. Il reste donc correct même si la
disposition des partitions varie d'une série à l'autre.

Le risque résiduel est un blocage dans les toutes premières millisecondes, avant
`setup()`. Il ne vient pas de ce code mais du chargeur et du démarrage de la
puce. Aucune voie d'installation ne peut le couvrir sans USB.

### 1. Licorice — *System update* → *Flash from SD card* (voie utilisée)

C'est la fonction du firmware d'origine. Elle accepte un `.bin` brut déposé à la
racine de la carte SD :

1. Copier `dist/x4c_change_region.bin` **à la racine** de la carte (pas dans un
   sous-dossier ; le message d'erreur du firmware le dit : « No .xota or .bin
   file in the root folder of the SD card »).
2. Menu **System update** → **Flash from SD card**.
3. Le firmware prévient lui-même : « Raw .bin files are not checked for model or
   version. Make sure it is firmware for this device. »

Ce qu'il fait, vérifié dans `Licorice_20261118-X4CLA.bin` :

- il appelle `esp_ota_get_next_update_partition()` → il écrit dans le slot qui
  **ne tourne pas** ;
- `esp_ota_set_boot_partition()` est **absent** du binaire ; l'écriture de
  `otadata` est donc faite à la main (`esp_partition_erase_range` +
  `esp_partition_write`), exactement comme le fait ce firmware.

Deux conséquences, qui sont la base de la sûreté de cette voie :

- **le firmware d'origine reste intact** dans le slot courant : revenir en
  arrière est une bascule `otadata`, pas un reflashage ;
- les contrôles qu'il applique avant d'écrire sont ceux décrits plus bas (puce
  compatible, image reconnue, taille qui tient dans le slot) — cette image les
  passe.

### 2. Combo Power + Up + Down (mode download ROM)

Sur la X4C, **Up est GPIO0**, la broche de strapping de l'ESP32-S3 (le profil de
la carte le dit : « GPIO0 is a boot strap — fine as a button as long as it isn't
held during reset »). Maintenir Up à la mise sous tension place la puce en **mode
download ROM**, pas dans un programme qui lirait la carte SD.

1. Appareil éteint, maintenir **Power + Up + Down**.
2. Brancher l'USB (l'appareil apparaît comme port série/JTAG).
3. Relâcher, puis écrire l'image avec la commande de la voie 3.

Le geste ne dépend d'aucun firmware : c'est du ROM, donc il fonctionne même si
l'application en place est cassée — à condition que le download série ne soit pas
verrouillé par un eFuse.

### 3. Mode download USB (écriture)

1. Être en mode download (voie 2, ou **Up** maintenu pendant la mise sous
   tension — GPIO0 bas au reset).
2. Écrire l'image à l'offset de `app0` relevé à l'étape 2 ci-dessus :

```
esptool.py --chip esp32s3 write_flash 0x10000 dist/x4c_change_region.bin
```

Rien n'est écrit sur `otadata` ni sur la table de partitions : seul le contenu
d'un slot est remplacé. Pour tester sans toucher au firmware d'origine, écrire
dans `app1` (offset relevé, `0x650000` ou `0x7F0000` selon la table) et basculer
ensuite depuis l'écran **OTA slot** — l'appareil démarre toujours sur le slot que
`otadata` désigne, donc rien ne change tant que la bascule n'est pas faite.

### 4. Mise à jour depuis la carte SD (`/update.bin`)

Valable seulement si le firmware actuellement installé est bâti sur le FreeInk
SDK **et** appelle la variante `checkBootCombo(SdUpdateOptions)` : au démarrage,
le combo **Back + Up** fait alors écrire `/update.bin` (racine de la carte) dans
le prochain slot OTA, repointe `otadata`, puis redémarre dessus.

Ce firmware-ci implémente son propre combo (**Back + Down** → autre slot) : il ne
lit jamais `/update.bin`. Cette voie ne vaut donc que pour un firmware qui appelle
la variante `SdUpdateOptions`.

Le firmware constructeur, lui, accepte bien un `.bin` brut à la racine de la
carte (c'est la voie 1) ; son canal `.xota` sous `/sdcard/XTCache/ota/` est
l'autre chemin, celui des mises à jour signées.

### 5. CrossPoint Reader unlock tool — en dernier

Depuis la page web de l'outil, déposer `dist/x4c_change_region.bin` comme image
`custom.bin` de l'appareil correspondant, puis laisser l'outil écrire l'image et
repointer `otadata`.

À réserver au cas où les voies précédentes sont inaccessibles : c'est la voie la
moins directe, et elle n'a pas été testée ici.

### Revenir en arrière

Sans rien reflasher, trois moyens — du plus simple au plus brutal :

1. **écran OTA slot** de ce firmware : cible = le slot qui contient l'original,
   **Confirm: switch**, l'appareil redémarre dessus ;
2. **Back + Down** maintenus à la mise sous tension : bascule directe vers
   l'autre slot, celui qui contient l'original ;
3. avec un câble : réécrire la sauvegarde complète.

```
esptool.py --chip esp32s3 write_flash 0x0 x4c-full-backup.bin
```

La sauvegarde contient bootloader, table de partitions, `otadata`, NVS de
calibration et les deux slots : la restaurer remet l'appareil exactement dans son
état d'origine.

## Compiler

```
tools/deliver.sh            # build x4c + x4pro, publie dist/ + SHA256SUMS
tools/deliver.sh --no-build # republie les binaires déjà construits
tools/deliver.sh --dry-run  # affiche le plan sans rien écrire
```

`pio run -t upload` n'est pas utilisé et ne doit pas l'être : cette cible écrit
aussi bootloader et table de partitions à `0x8000`, ce qui repartitionnerait un
appareil dont la table diffère (lots `app1` à `0x7F0000`). L'écriture se fait
toujours par `esptool` à l'offset de `app0`.

Aucune table de partitions n'est livrée dans le dépôt : à la compilation,
PlatformIO utilise le `default_16MB.csv` du framework Arduino, sélectionné par
`board_build.flash_size = 16MB`. C'est suffisant parce que rien de cette table
n'atteint les images — le firmware lit la table réelle de l'appareil au runtime
et l'écriture se fait à un offset relevé sur la machine. Vérifié : build avec et
sans fichier de table donnent le même binaire, à l'horodatage et au SHA-256
près.

Pas de chemin absolu dans la configuration : le SDK est lu depuis
`vendor/freeink-sdk`. Pour la chaîne d'outils, le script utilise `$PIO` s'il est
défini, sinon `.pio-venv/bin/pio`, sinon `~/.platformio/penv/bin/pio`, sinon
`pio` du PATH ; pour le core, `$PLATFORMIO_CORE_DIR` s'il est défini, sinon
`.pio-core` local.

```
PIO=/chemin/vers/pio PLATFORMIO_CORE_DIR=/chemin/vers/.pio-core tools/deliver.sh
```

Build direct : `pio run` (envs `x4c` et `x4pro` par défaut).

`tools/file_prefix_map.py` ajoute `-ffile-prefix-map` en `pre:` : les binaires ne
contiennent aucun chemin absolu de la machine de build (vérifié : 0 occurrence de
`/home/` ou `/projects/` dans les deux images). Deux compilations successives ne
diffèrent que par les métadonnées de build (`esp_app_desc`, SHA de l'ELF).

## Aperçu sans matériel

```
tools/preview.sh    # -> build/preview-{menu,region,slot}.png
```

Compile `src/view.cpp` (le code de dessin réel) contre l'adaptateur d'affichage
host du SDK, rend les trois écrans en 800x480 et les convertit en PNG.

## Arborescence

```
src/main.cpp              bring-up, NVS, bascule otadata
src/view.cpp|h            dessin des écrans, sans dépendance Arduino
platformio.ini            base + envs x4c / x4pro
tools/file_prefix_map.py  supprime les chemins absolus des binaires
tools/deliver.sh          build + publication dans dist/
tools/preview.cpp         rendu des 3 écrans sur l'host, avec le vrai code de layout
tools/preview.sh          compilation + conversion PBM -> PNG
tools/partition_info.py   lecture/contrôle de la table de partitions réelle
vendor/freeink-sdk/       SDK FreeInk épinglé (e41f683), MIT
```

## Licence

Code de ce dépôt : MIT (`LICENSE`). SDK et dépendances : voir
`THIRD_PARTY_NOTICES.md` et `vendor/freeink-sdk/LICENSE` / `NOTICE`.

La bascule ne touche que la clé `region` : `screenType` et les autres clés de
`hw_calib` restent intactes.
