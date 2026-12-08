# AGENTS.md – firmware ESPHome du lampadaire LSC 3221699 (pour agent IA)

Objectif : maintenir, compiler et déployer un firmware ESPHome personnalisé pour le **LSC Smart Connect Floor Lamp**
(Action, réf. 3221699, puce Beken **BK7238**, module Tuya T1-U-HL). Ce dossier contient **les sources** (le dépôt amont
ne contient que des binaires). Le README.md est la version humaine ; ce fichier est la référence pour un agent.

## Ce que fait la lampe

Deux `light` Home Assistant, rien d'autre de visible :

| Entité | Matériel | Plateforme ESPHome |
|---|---|---|
| `Pied` | LED analogiques RGB + **un seul** canal blanc (pas de température de couleur) | `rgbw`, `color_interlock: false` (RGB et blanc ensemble) |
| `Barre` | 3 tubes × 32 LED adressables SM16703P, ordre **GRB** | `beken_spi_led_strip` (SPI MOSI = P16) |

Entités auxiliaires : `Vitesse des effets` (number 1–100, commune aux deux lumières), `Barre - Mode palette`
(Uniforme / Dégradé / Zones), `Barre - Couleur 1/2/3` (16 couleurs nommées), `Signal Wi-Fi` (%), `Adresse IP`,
boutons Redémarrer / Mode sans échec.
Effets barre (16) : Palette statique, Arc-en-ciel, Vague, Respiration, Coucher de soleil, Feu, Cheminée, Bougie,
Feu de camp, Lave, Braises mourantes, Météores, Scanner, Scintillement, Pluie (Matrix), Feux d'artifice.
Effets pied (5) : Respiration, Bougie, Cheminée, Arc-en-ciel lent, Coucher de soleil.

## Fichiers

| Fichier | Rôle |
|---|---|
| `floor-lamp.yaml` | Config principale (Wi-Fi compilé via `secrets.yaml`) |
| `floor-lamp-keepwifi.yaml` | Variante : **aucun Wi-Fi compilé**, reprend le SSID/mot de passe déjà stockés dans la lampe ; clé API distincte (`api_key_2`), nom d'appareil à adapter |
| `bar_effects.h` | Tous les effets (C++), horloge, courbe de vitesse, logique de « prise de main » |
| `secrets.yaml.example` | Modèle des secrets. Copier en `secrets.yaml` (**ignoré par git, ne jamais commiter**) |
| `README.md` | Documentation humaine, plan de test |

## Matériel (GPIO)

Source : démontage Elektroda (topic 4181190, OpenBeken), **validé sur lampe sous ESPHome**.

| Fonction | GPIO |
|---|---|
| Pied rouge / vert / bleu / blanc (PWM) | P8 / P24 / P9 / P26 |
| Barre (data SM16703P, SPI) | P16 (le seul GPIO supporté par `beken_spi_led_strip` sur BK7238) |
| Récepteur IR | P23 (récepteur seul, codes non relevés, aucune action) |
| Micro / mode musique | GPIO inconnu → **non implémenté** |

`num_leds: 96` (substitution). Elektroda dit aussi 97. `pwm_inverted: "false"` (substitution) si le PWM est inversé.

## Pré-requis et build

- ESPHome **2026.10.2** (la lampe d'origine tourne sur cette version), LibreTiny v1.13.0 (embarqué par ESPHome), Python 3.12+.
- Cible : bloc `bk72xx:` + `board: generic-bk7238-tuya` (**bootloader Tuya**, partitions Tuya). Ne pas utiliser une carte
  BK7238 générique sans vérifier le schéma de flash.

```bash
cd custom-3221699
uv venv .venv && uv pip install --python .venv/bin/python "esphome==2026.10.2"
cp secrets.yaml.example secrets.yaml      # remplir : wifi, ap_password, ota_password, api_key (+ api_key_2)
.venv/bin/esphome config  floor-lamp.yaml # valider
.venv/bin/esphome compile floor-lamp.yaml # ~1 min (la 1re fois : toolchains PlatformIO)
```

Clé API : `openssl rand -base64 32`. Sortie : `.esphome/build/<nom>/.pioenvs/<nom>/*.uf2`
(`esphome_2026.10.2_generic-bk7238-tuya_bk7238_lt1.13.0.uf2`). Taille : flash ~71 % de 1 083 136 octets, RAM ~22 %.
**Ne jamais publier un `.uf2` / `.bin` compilé** : il contient le mot de passe Wi-Fi et la clé API (`dist/` est ignoré).

## Envoyer le firmware (par adresse IP)

Deux cas selon ce qui tourne sur la lampe.

1. **Firmware d'origine (2.0.3.2, seb5594)** : interface Web ESPHome avec OTA, endpoint `POST /update` (formulaire `file`) :
   ```bash
   curl -F "file=@<fichier>.uf2" http://<IP>/update      # attendu : "Update Successful!"
   ```
2. **Ce firmware** (OTA web désactivé, `/update` = 404) : OTA natif ESPHome, chiffré, mot de passe `ota_password` :
   ```bash
   .venv/bin/esphome upload floor-lamp.yaml --device <IP>
   ```

La lampe redémarre (~30 s) et revient à la même IP. Contrôle en lecture seule : `curl -N http://<IP>/events` (SSE : titre,
version, états de toutes les entités). Les entités changent par rapport à l'original (`Socle`+`Blanc` → `Pied`) :
réadopter l'appareil dans Home Assistant avec la clé API.

### Garder le Wi-Fi d'une lampe sur un autre réseau

ESPHome, sans réseau Wi-Fi compilé (`ap:` seul), recharge les identifiants **enregistrés** dans la lampe (clé de stockage
fixe, cf. `wifi_component.cpp`). `floor-lamp-keepwifi.yaml` s'en sert (`ssid`/`password` retirés par `!remove`).
Adapter `device_name` (ex. `lsc-3221699-<fin de MAC>`) et la clé `api_key_2`. **Risque** : si la lampe n'avait pas de Wi-Fi
enregistré (identifiants compilés dans l'ancien firmware), elle ne se connecte pas : elle ouvre le point d'accès
`Lampadaire-3221699` (portail captif) pour saisir le Wi-Fi.

### Récupération

AP de secours `Lampadaire-3221699` (mot de passe `ap_password`) + portail captif ; bouton « Mode sans échec » ; reflash OTA ;
en dernier recours UART (`ltchiptool`, pastilles RX/TX1 sur la carte). L'UF2 d'origine est à télécharger dans la release
amont `3221699-lsc-smart-connect-floor-lamp` (non conservé ici).

## Conception des effets – pièges à respecter

1. **Boucle sans saut** : toute formule qui dépend de la phase `ph` (cycle [0,1[) doit avoir un nombre **entier** de
   périodes par cycle (facteurs de `ph` entiers). Sinon, saut visible à chaque cycle. Les têtes (météores, gouttes) entrent
   hors barre avec un bord d'attaque lisse (pas d'apparition brutale).
2. **Vitesse exponentielle** (`bar::rate`) : slider 1 → 1 cycle / 5 min, 50 ≈ 18 s, 100 = 1 cycle/s. Phase **cumulée**
   par lumière (`bar::Clock`) : un changement de vitesse ne fait pas sauter l'animation. `bar::events` règle la fréquence
   des événements aléatoires (étincelles, gerbes). Une horloge par lumière (barre et pied peuvent animer ensemble).
3. **Luminosité** : les effets de la barre (`addressable_lambda`) n'écrivent pas la luminosité, ESPHome l'applique à la
   sortie : le slider marche pendant un effet. Les effets du pied écrivent `rgbw` via un `LightCall` avec
   `set_publish(false)` + `set_save(false)` (sinon flood API et usure flash) et **ne touchent pas à la luminosité**.
4. **Prise de main (HomeKit / Matter)** : un changement de couleur sans nom d'effet laisse tourner l'effet. `on_state`
   (`bar::on_bar_state`, `bar::on_pied_state`) détecte un vrai changement de couleur et coupe l'effet
   (`set_effect("None")`). Un changement de luminosité seul ne touche pas la couleur → l'effet continue.
   Exceptions : effets qui suivent la couleur (Vague, Respiration, Météores, Scanner, Scintillement ; Respiration du pied)
   et **Palette statique** (ignore la couleur de la lumière, utilise les sélecteurs). Tolérance 0,02 (~5/255) pour
   les arrondis HS↔RGB de HomeKit. Un log `takeover` apparaît à chaque coupure (diagnostic).
5. **Mémoire** : effets à état limités à `MAXN = 128` LED. Restauration à chaque boot : lumières `RESTORE_DEFAULT_OFF`,
   sélecteurs/vitesse `restore_value: true`.
6. **Mise à jour automatique du firmware d'origine : volontairement absente** (elle écraserait la version perso).
7. Hypothèse : LED 0 = bas de la barre (flammes en bas, gouttes qui descendent). À inverser si ce n'est pas le cas.

## État de vérification

| Élément | État |
|---|---|
| `esphome config` / `compile` | vérifié |
| OTA vers lampe (d'origine → ce firmware, puis ce firmware → lui-même) | vérifié sur 2 lampes |
| Wi-Fi conservé (variante keepwifi) | vérifié sur 1 lampe |
| Boucle des effets sans saut | corrigé, validé visuellement par l'utilisateur sur la lave ; autres effets : revue de code |
| Prise de main via HomeKit/Matter | implémenté, **non testé de bout en bout** (diagnostic : logs `takeover`) |
| IR | récepteur + logs (bruit possible), aucune action définie |
| Micro, minuterie, E1.31/WLED, scènes Tuya, groupes, langue | **non reconstruits** (firmware d'origine propriétaire, sources introuvables) |

## Règles de maintenance

- Ne jamais commiter `secrets.yaml`, les `.uf2` / `.bin` compilés, ni les identifiants Wi-Fi / clés API (déjà dans `.gitignore`).
- Changer un effet : modifier `bar_effects.h` (logique) et `floor-lamp.yaml` (déclaration), `esphome compile`, flasher, tester
  visuellement un cycle complet **à vitesse basse** (c'est là que les sauts se voient).
- Ne pas flasher sans l'accord explicite du propriétaire de la lampe ; ne pas pousser vers le dépôt amont `seb5594/…`.
- Ajouter un effet : une fonction dans `bar_effects.h`, une entrée `addressable_lambda` (barre) ou `lambda` (pied) dans le YAML ;
  si l'effet ne dépend pas de la couleur de la lumière, ne pas l'ajouter à `bar_follows_color` ; vérifier la boucle (point 1).
