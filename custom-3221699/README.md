# Lampadaire LSC Smart Connect 3221699 – firmware ESPHome personnalisé

> Agent IA : lire [AGENTS.md](AGENTS.md) en premier (architecture, build, déploiement par IP, pièges).

BK7238 (module Tuya T1-U-HL), cible `bk72xx` / `generic-bk7238-tuya` (bootloader Tuya).
Deux entités `light` : **Pied** (RGB + blanc) et **Barre** (LED adressables).

> Reconstruction depuis zéro : les sources du firmware d'origine (v2.0.3.2, seb5594) sont introuvables.
> Fonctions perdues par rapport à l'original : voir « Écarts » plus bas.

## Versions pour reproduire le build

| Élément | Version |
|---|---|
| ESPHome | 2026.10.2 (celle de la lampe actuelle) |
| LibreTiny | celle fournie par ESPHome 2026.10.2 (la lampe actuelle : v1.13.0) |
| Python | 3.12+ (testé 3.14) |

```bash
uv venv .venv && uv pip install --python .venv/bin/python "esphome==2026.10.2"
```

## Compiler

```bash
cd custom-3221699
cp secrets.yaml.example secrets.yaml   # puis remplir (jamais commité : .gitignore)
../.venv/bin/esphome compile floor-lamp.yaml
```

Sortie : `dist/floor-lamp-3221699-custom.esphome-ota.uf2` (copie de `.esphome/build/…/esphome_2026.10.2_generic-bk7238-tuya_bk7238_lt1.13.0.uf2`). Dernière compilation : RAM 21,7 %, flash 71,3 % (772 048 / 1 083 136 octets), LibreTiny 1.13.0.

## Installer en OTA (depuis le firmware actuel)

1. Sauvegarde : notez le firmware actuel (UF2 2.0.3.2 de la release, sert de retour arrière).
2. Ouvrir `http://192.168.1.64/`, section OTA, envoyer le `.uf2` compilé (même format que la release).
3. La lampe redémarre. Si le Wi-Fi échoue : point d'accès `Lampadaire-3221699` (mot de passe `ap_password`).
4. Dans Home Assistant, l'appareil garde son nom, mais les entités changent (`Socle` + `Blanc` → `Pied`, etc.) : réadopter.

**Récupération** : mode sans échec (bouton « Mode sans échec ») et boucle de reboot → safe mode ESPHome ; reflash OTA du UF2 d'origine ; en dernier recours UART (`ltchiptool`) – pastilles RX/TX1 sur la carte.
Aucune mise à jour automatique du firmware d'origine n'est reprise.

## Utilisation dans Home Assistant

- **Pied** : une entité, mode `rgbw` (`color_interlock: false` → RGB et blanc simultanés). Le blanc est **un canal unique**, pas de température de couleur.
- **Barre** : une entité, 16 effets, la luminosité de la lumière s'applique à tous.
  - Base : *Palette statique, Arc-en-ciel, Vague, Respiration, Coucher de soleil*.
  - Cheminée et flammes : *Feu, Cheminée, Bougie, Feu de camp, Lave, Braises mourantes*.
  - Animations : *Météores, Scanner, Scintillement, Pluie (Matrix), Feux d'artifice*.
  - Hypothèse : LED 0 = bas de la barre (flammes en bas, gouttes qui descendent) ; inverser si c'est l'inverse.
- **Pied** : 5 effets sur le même `light` : *Respiration* (garde la couleur choisie), *Bougie, Cheminée, Arc-en-ciel lent, Coucher de soleil*. Les effets du pied pilotent la couleur : après un effet, la couleur reste celle de la dernière image.
- **Vitesse des effets** (1–100, commune à la barre et au pied) : courbe exponentielle, 1 = un cycle en 5 min, 50 ≈ 18 s, 100 = 1 cycle/s ; pour les effets aléatoires (étincelles, éclairs, gerbes) elle règle la fréquence.
- Entités auxiliaires : *Barre – Mode palette* (Uniforme / Dégradé / Zones), *Couleur 1/2/3* (16 couleurs nommées), *Vitesse des effets*. Seul signal de diagnostic : *Signal Wi-Fi* (%), plus *Adresse IP* et les boutons Redémarrer / Mode sans échec.
- Compromis : HA n'a pas de sélecteur multi-couleurs natif. Choix retenu : listes de couleurs nommées (fiable, sans YAML). Couleur libre par zone = non fait (un `text` hex serait possible).
- Redémarrage : état (on/off, couleur, luminosité, effet, sélecteurs, vitesse) restauré ; défaut éteint. Pas de réglage « à la mise sous tension » à l'exécution.

## Plan de test sur la lampe (rien n'est vérifié matériellement)

1. Pied : allumer, rouge/vert/bleu isolés → les bons canaux ? Blanc seul ? RGB+blanc ensemble ? Si inversé (100 % = éteint) : `pwm_inverted: "true"`.
2. Pied : luminosité 10/50/100 %, passage couleur → blanc → couleur.
3. Barre : couleur unie rouge/vert/bleu (ordre GRB correct ?). Nombre de LED : tout allumé, dernière LED atteinte ? Ajuster `num_leds` (96 ou 97).
4. Barre : chaque effet ; changer la luminosité **pendant** l'effet (doit s'appliquer sans reset) ; vitesse.
5. Palette statique : modes Uniforme/Dégradé/Zones, changer chaque couleur.
6. Redémarrer (bouton, puis coupure secteur) : état restauré ? Pas de reboot spontané en changeant de couleur/effet (watchdog, mémoire) ?
7. IR : appuyer sur la télécommande, relever les codes dans les logs (`esphome logs`), puis ajouter des `on_*`.
8. Réactivité API : glisser la luminosité depuis HA.

## Vérifié / non vérifié

| | État |
|---|---|
| YAML valide (`esphome config`) | vérifié |
| Compilation | vérifiée (succès, 1 avertissement ESPHome sur le mot de passe OTA) |
| GPIO, polarité, nombre de LED, ordre GRB | issus d'Elektroda, **à tester** |
| Luminosité appliquée aux effets lambda | attendu d'après ESPHome, **à tester** |
| Mémoire/flash BK7238, fluidité 96 LED | **à tester** |
| IR | récepteur + logs seulement (codes inconnus) |
| Micro / mode musique | **perdu** (GPIO inconnu) |

## Écarts avec le firmware d'origine

- Perdus ou non reconstruits : 40 scènes Tuya (Iceland blue…), groupes de lumières, minuterie d'arrêt, synchro E1.31 / WLED-Stream, choix de langue, comportement à la mise sous tension, capteur « motif du redémarrage », bouton réinitialisation d'usine.
- Nouveau : un seul `light` par zone, effets réglables, palettes statiques.
