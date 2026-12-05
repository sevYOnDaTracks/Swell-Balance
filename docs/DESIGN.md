# Swell Balance — notes de conception et de validation

Version 0.1.0, 4 décembre 2026. Plugin d'effet VST3 + AU (arm64), JUCE 8.0.10 / CMake.
Identifiants stables : fabricant `Swel`, code plugin `Sbln`, bundle `fr.swell-audio.balance`
(même fabricant que les autres plugins Swell installés, sous-type libre).

## 1. Choix du moteur : STFT + overlap-add

| Critère | Banque de crossovers (Linkwitz-Riley) | STFT pondérée (retenue) |
|---|---|---|
| Reconstruction à gain unitaire | passe-tout (amplitude plate, phase tournée) : le test d'annulation à Amount 0 échoue | exacte : racine de Hann en analyse et en synthèse, 75 % de recouvrement, somme constante. Mesuré : résidu < -138 dBFS |
| Latence | ~0 | N échantillons, fixe et déclarée |
| Résolution dans le grave | bonne | 23 Hz par bin en Normal, 11,7 Hz en High (48 kHz) |
| Mix et Delta alignés | déphasage entre wet et dry | wet à phase nulle : Mix et Delta s'annulent proprement |

Qualité = taille de FFT (mise à l'échelle avec la fréquence d'échantillonnage) :

| Qualité | 44,1 / 48 kHz | 88,2 / 96 kHz |
|---|---|---|
| Low Latency | 1024 (21–23 ms) | 2048 |
| Normal | 2048 (43–46 ms) | 4096 |
| High | 4096 (85–93 ms) | 8192 |

Changer de qualité change la latence déclarée : le plugin coupe le son environ 10 ms, bascule,
attend que le nouveau tampon soit rempli, puis remonte. La nouvelle latence est signalée à
l'hôte depuis le thread principal (timer à 10 Hz).

## 2. Chaîne de traitement (par trame de N/4 échantillons)

1. Spectre de puissance de la source de détection (entrée, ou sidechain externe), étalonné
   pour que la somme des bins vaille le carré moyen du signal.
2. Énergie dans 61 bandes au 1/6 d'octave de 20 Hz à 20 kHz : grille interne plus fine que
   les 4 régions. Pondération triangulaire en log-fréquence, élargie à au moins 1,5 bin dans le grave.
3. Enveloppe spectrale lissée : gaussienne d'1/3 d'octave.
4. Normalisation de niveau robuste. Niveau = médiane du profil long terme + médiane pondérée
   de l'écart de chaque bande à sa propre mémoire. Les bandes vides ne votent pas. Les bandes
   instables (grave d'un kick, notes intermittentes) votent moins : poids 1 / (1 + variance / 36 dB²).
   C'est ce qui empêche un kick d'incliner tout le spectre.
5. Référence = 0,2 × profil moyen de la source (mémoire de 4 s) + 0,8 × tendance large
   (ajustement quadratique pondéré du profil en log-fréquence).
6. Écart = référence − enveloppe courante, rendu de médiane nulle : la partie adaptative ne
   fait que remodeler le spectre, ce n'est jamais un gain global.
7. Loi de correction :
   - zone neutre de 0,75 dB (genou doux) ;
   - boosts × 0,8, coupes × 1,0 ;
   - plafonds doux : +8 dB et -12 dB (tanh) ;
   - les boosts ne sont permis que dans les bandes où la source a du contenu (pertinence).
8. Préférences : courbe Σ poids_région × préférence × 0,8 dB, ajoutée à la correction et
   mise à l'échelle par Amount.
9. Squash : voir § 4.
10. Confiance par bande = porte absolue (−100 à −84 dB par bande) × niveau relatif à la mémoire
    de la bande (−24 à −12 dB) × porte globale. La porte globale compare le niveau de la trame
    à −66…−54 dBFS et au niveau long terme de la source (−30…−18 dB). Si la confiance est
    faible, la correction revient à 0 : rien n'est calculé sur le souffle entre deux phrases.
11. Lissage en fréquence de la correction : au moins 1/3 d'octave et au moins 2 bins FFT.
    Cela garde les filtres équivalents courts (pas de repliement temporel).
12. Plage traitée (poignées) × région activée, transitions en cosinus d'1/2 octave aux deux extrémités.
13. Attack / Release par bande. Retour accéléré (≤ 60 ms) quand la source s'arrête.
14. Compensation de sonie : rapport des puissances K-pondérées entrée/sortie, moyenné en dB
    sur environ 2 s avec un seuil relatif (comme le LUFS), appliquée seulement pendant que la
    source joue et seulement dans la plage traitée. Limite ±6 dB.

## 3. Correspondance des réglages

| Valeur | 0 | 2 | 3 | 4 | 5 | 6 | 8 | 10 |
|---|---|---|---|---|---|---|---|---|
| Attack (ms) | 5 | 11 | 17 | 26 | **39** (défaut) | 58 | 132 | 300 |
| Release (ms) | 30 | 75 | **119** (défaut) | 189 | 300 | 475 | 1194 | 3000 |

Formules : attack = 5 × 60^(v/10) ms ; release = 30 × 100^(v/10) ms. Ce sont des constantes
de temps (63 %) par bande. La trame fait 10,7 ms en Normal à 48 kHz : en dessous, la réaction est quasi immédiate.

- **Amount 0–10** : intensité de la correction adaptative et des préférences (0 = transparent).
- **Préférences ±10** : ±8 dB de décalage de cible à Amount 10.
- **Squash 0–10** : ratio de contrôle dynamique par bande de 1:1 à 4:1, indépendant d'Amount.
- **Wet Trim ±12 dB**, **Mix 0–100 %**, **Output ±24 dB**.
- **Bypass** : paramètre de bypass exposé à l'hôte ; il garde la latence (dry aligné).

## 4. Squash et calibration (vérifiables)

Pour chaque bande, seuil = référence de la bande (moyenne glissante sur 3 s, pondérée par la
confiance) + 3 dB + **Cal**.
Réduction = (Squash / 10 × 0,75) × excès au-dessus du seuil, avec un genou de 6 dB.

- Cal positif : seuil plus haut, moins de contrôle.
- Cal négatif : contrôle permanent plus dense.

Mesuré sur bruit rose stationnaire, Squash 10, Amount 0, coupe moyenne de 0,5 à 8 kHz avant compensation :

| Cal | Coupe théorique (signal parfaitement stable) | Mesurée |
|---|---|---|
| +6 | 0,00 | 0,00 |
| 0 | 0,00 | −0,26 |
| −3 | −0,56 | −1,44 |
| −6 | −2,22 | −3,40 |
| −9 | −4,30 | −5,34 |
| −12 | −6,12 | −6,98 |

L'écart de 0,9 à 1,1 dB est dû aux fluctuations naturelles du bruit dans chaque bande :
le genou redresse les pointes. Il est monotone et reproductible.

## 5. Ce qui est vérifié (mesuré par les tests)

Tests hors ligne : `tests/OfflineTests.cpp`, rapport dans `test_output/report.txt`.
46 vérifications, 0 échec.

- **Transparence** : impulsion, Amount 0, Squash 0, gains à 0. Latence mesurée = déclarée pour
  3 fréquences × 3 qualités. Résidu après alignement et inversion de polarité : −138 à −156 dBFS.
  Extrait vocal de 20 s : −141 dBFS crête, −166 dBFS RMS.
- **Mix 0 %** (Amount 10, Squash, préférences actives) : résidu exactement nul. Bypass : exactement nul.
- **Adaptatif** : bosse de +8 dB à 300 Hz entre 4 et 7 s sur bruit rose. La correction passe
  de +0,2 dB à −3,2 dB (réaction à 63 % en 100 ms). Elle se relâche à −1,8 dB pendant la bosse
  (la mémoire de la source l'absorbe peu à peu) et revient à +0,3 dB après (63 % en 104 ms).
  Courbe : `test_output/adaptive_300Hz.csv`.
- **Silence** : phrase / bruit à −70 dBFS / silence numérique, avec Amount 10 et Highs +10.
  - Bruit inchangé à +0,13 dB près à partir de 20 ms après la phrase, et à 0,00 dB après 0,5 s.
  - Silence numérique reste silence.
  - Aucune valeur non finie, aucun clic.
  - Pré-écho avant une attaque : 57 dB sous la crête de la phrase.
  - Les 20 premières ms après une coupure franche de 45 dB contiennent la traînée du filtre à
    phase nulle, masquée par la fin de la phrase (voir § 7).
- **Invariance de niveau** : sauts de +12 dB et de −24 dB. La courbe change de 0,3 à 0,5 dB
  au maximum, et d'au plus 0,35 dB d'un bloc à l'autre au moment du saut.
- **Batterie** : correction de 3 à 12 kHz sur les kicks contre entre les kicks : écart de 0,83 dB
  (Squash 0) et 0,63 dB (Squash 6).
- **Sonie** (BS.1770 non fenêtrée), extrait vocal : écart de −0,4 à +0,6 LU pour Amount 5 et 10,
  Body, Presence, Air et Squash 6.
- **Tailles de buffer** : 1, 32, 64, 441, 512, 1024, 2048 et aléatoire donnent une sortie
  identique au bit près, à 44,1, 48 et 96 kHz. Automation d'Amount et de Mix avec changement
  de qualité en cours de lecture : sortie finie.
- **Mono** : transparent à Amount 0.
- **Routage** :
  - Delta = sortie − entrée alignée (erreur 0) ;
  - l'écoute du détecteur rend la clé sidechain alignée (résidu nul) ;
  - la clé externe pilote la correction (−3,6 dB à 300 Hz) ;
  - le mode lié garde le placement stéréo (écart 0) ;
  - les poignées de plage donnent 0,000 dB hors plage.
- **CPU** : environ 0,3 % d'un cœur M4 Pro par instance stéréo.

Tests hôte : `tests/HostTest.cpp`, sur les binaires installés, rapport dans `test_output/host_report.txt`.
VST3 et AU, à 44,1, 48 et 96 kHz, avec des buffers de 64, 333 et 1024 :
- latence correcte ;
- automation d'Amount et de Mix ;
- sauvegarde puis rechargement dans une nouvelle instance : valeurs identiques (AU exact,
  VST3 au pas de quantification près) et son rappelé identique au bit près.

Validateurs :
- `auval -v aufx Sbln Swel` : AU VALIDATION SUCCEEDED, avec un avertissement d'arrondi sur la
  valeur par défaut de Lows Freq.
- pluginval, rigueur 10 : SUCCESS en VST3 et en AU.

## 6. Choix de conception propres à Swell (ni mesurés contre une référence, ni imposés)

- STFT à phase nulle plutôt que phase minimale : Mix et Delta propres, au prix d'une latence
  et d'une petite pré-oscillation.
- Pondération profil/tendance (0,2 / 0,8), zone neutre de 0,75 dB, asymétrie boost/coupe,
  plafonds +8 / −12 dB.
- Régions en partition de l'unité : gaussiennes de 0,85 octave, shelves pour Lows et Highs.
  Le point de chaque région est son centre (défauts 120 Hz, 500 Hz, 2,5 kHz, 8 kHz).
- Compensation de sonie automatique et permanente. Wet Trim permet d'affiner.
- Squash indépendant d'Amount, réglé par son propre bouton.
- Pas de bouton « set » automatique pour Wet Trim et Squash Cal dans cette version.

## 7. Limites connues, différences encore audibles possibles

- **Latence de 43 ms en Normal** : en direct, il faut le mode Low Latency (21 ms).
- **Traînée de phase nulle** : après une coupure franche de forte amplitude (montage sec), une
  traînée de 5 à 10 ms peut dépasser le bruit de fond de 15 à 25 dB. Elle reste 50 à 60 dB sous
  le signal, donc masquée en pratique.
- **Dépassement après un déséquilibre long** : quand une bosse dure plusieurs secondes, la
  mémoire de la source en absorbe une partie. À sa disparition, la correction dépasse brièvement
  zéro dans l'autre sens (+1,7 dB à 300 Hz dans le test) avant de revenir sous 0,5 dB en environ 2 s.
- **Grave en Normal** : la correction ne peut pas varier plus vite que sur environ 2 bins
  (environ 50 Hz). Pour des corrections fines sous 100 Hz, il faut la qualité High.
- **Effet de pompe sur batterie** : quand le kick est coupé, la compensation de sonie relève
  un peu le reste. Elle est stable d'une frappe à l'autre (< 1 dB), mais c'est un choix à
  confirmer à l'oreille.
- **Aucune comparaison avec bloom** n'a été faite à ce stade. Les réglages ci-dessus sont des
  choix Swell, pas une imitation calibrée.

## 8. Vérifications restant à faire dans FL Studio

1. Options > Manage plugins > Find installed plugins ; vérifier que « Swell Balance » apparaît
   en VST3 et en AU (FL Studio 21+).
2. Charger sur une voix mono puis stéréo. Amount à 0 : comparer au contournement (aucune
   différence audible, PDC correct).
3. Latence : Mixer > icône de la tranche > vérifier la compensation (2048 échantillons à 48 kHz
   en Normal). Changer Quality pendant la lecture : coupure d'environ 50 ms, puis
   réalignement. Vérifier que FL met bien à jour la PDC ; sinon, arrêter et relancer la lecture.
4. Sidechain : router une autre piste vers l'entrée sidechain de la tranche (clic droit sur la
   tranche source > « Sidechain to this track »), activer « External sidechain », vérifier
   l'écoute Detector.
5. Automatiser Amount et Mix (clic droit > Create automation clip), sauvegarder le projet,
   fermer FL, rouvrir : valeurs, A/B et son identiques.
6. Tester à 44,1, 48 et 96 kHz et avec des buffers de 64 à 2048 (Options > Audio settings).
7. Redimensionner la fenêtre (coin bas droit), double-cliquer pour revenir aux défauts,
   Shift + glisser pour le réglage fin, cliquer sur une valeur pour la saisir.
8. Écoute : fins de mots et sifflantes sur voix ; kick et cymbales sur boucle de batterie ;
   toujours à niveau perçu égal (la compensation automatique s'en charge en grande partie,
   Wet Trim pour affiner).

## 9. Compiler

```bash
cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 12
./build/SwellBalanceTests_artefacts/Release/SwellBalanceTests ../Swell-Tide/proto/audio/raw.wav test_output
./build/SwellBalanceHostTest_artefacts/Release/SwellBalanceHostTest ../Swell-Tide/proto/audio/raw.wav test_output/host_report.txt
```

La compilation copie automatiquement les plugins dans `~/Library/Audio/Plug-Ins/VST3` et `~/Library/Audio/Plug-Ins/Components`.

## 10. Banque de presets d'usine (24) et changements moteur associés

Source : `Source/presets/FactoryPresets.cpp` (valeurs, catégories, mots-clés, descriptions FR « quand le choisir + premier réglage » et « à écouter en bypass »). Chaque entrée commence par un commentaire « Hear: … » écrit avant les valeurs. Navigateur : `Source/ui/PresetBrowser.cpp`. Hôte : programme 0 = Init, programmes 1-24 = la banque (VST3 : liste de programmes ; AU : factory presets, 25 vus par auval).

**Changements moteur faits pendant la calibration** (46 tests hors ligne toujours verts) :
- une correction qui passe d'un boost à une coupe suit l'Attack (et non le Release) : supprime les pics +5 dBFS en attaque de voyelle ;
- la rampe du makeup suit l'Attack ;
- Squash a sa propre référence `sqRef`, lissée sur l'enveloppe 1/3 d'octave, montée 0,5 s / descente 3 s, gelée pendant les silences : Squash 6 / Cal 0 coupe environ 0,85 dB en moyenne sur une voix sèche (il coupait 3-6 dB) ;
- le makeup est mesuré et appliqué seulement dans la plage et les régions actives : une région désactivée reste vraiment intacte ;
- les fréquences log sont arrondies à 0,01 Hz (le rappel exact des presets n'en dépendait pas, mais la comparaison des sessions oui) ;
- `setStateInformation` force chaque paramètre sur la valeur sauvée : sinon un booléen gardait la valeur brute écrite par l'hôte (ex. 0,47), révélé par pluginval VST3 dès l'ajout de la liste de programmes.

**Mesures clés** (rendus hors ligne, comparés à loudness égale ; « voix » = stems de voix sèches du projet, micro non identifié : aucune mesure n'est « testée sur SM7B ») :

| Preset | Matériau | Résultat |
|---|---|---|
| SM7B · Open Lead | voix sombre (projetée + shelf −8 dB) | présence 1,5-5 kHz +5,6 dB, voyelles −0,3, sibilantes +0,4 ; dans le beat, lead/beat 1,5-5 kHz +5,6 dB |
| SM7B · Close Mic Control | voix avec gonflements 180 Hz | écart gonflé/calme 8,9 → 6,0 dB, corps des passages calmes +1,3 dB, aigu intact. Sur la même prise Open Lead ne réduit que 0,6 dB |
| Spoken · Steady Tone | phrases hors axe | écart d'aigu entre phrases −9,6 → −4,7 dB |
| 808 · Even Notes | 808 avec note dominante | écart-type par trame 6,3 → 4,2 dB |
| 808 · Small Speaker Lift | boucle 808 / sinus pur | harmoniques +1,8-2,2 dB ; sur un sinus seule une fuite négligeable monte (part 180-1400 Hz −33 → −32 dB) |
| DI Bass · Even Out | basse synthétique (Karplus-Strong) | écart-type des notes 4,03 → 3,17 dB |
| Kick · Short Boom | kick + résonance 52 Hz | queue −1,0 dB, attaque +0,1 dB |
| Hats · Soft Accents | charleston accentuée | accents −3,6 dB, coups légers +0,3 dB |
| Drum Bus · Tight Lows | boucle batterie | corps 25-120 ms −1,6 dB, transitoire +0,1 dB |
| Mix Bus · Cymbal Ease | drop de mix | 6-12 kHz −1,9 dB sur les passages forts, −0,4 dB sur les calmes |
| Mix Bus · Steady Low End | drop de mix | sauts de grave (p95, 0,5 s) 24,0 → 21,1 dB |

**Promesses revues après mesure** : « Dense Punch » est devenu « Drum Bus · Tight Lows » (le moteur retire du gonflement, il n'ajoute pas de punch) ; « Tame Picks » est devenu « Acoustic · Smooth Strums » (la note entière s'adoucit, l'attaque n'est pas isolée) ; Chorus Edge Tamer adoucit aussi un peu les couplets ; Doubles · Make Room recule les doublures surtout par leur niveau (−1,5 LU) : à loudness égale, le rapport lead/doublures ne bouge presque pas (13,5 → 13,0 dB en 1,5-5 kHz). Wet Trim est réglé (+1 à +2 dB) sur les presets qui perdent régulièrement plus de 1 LU, pour que le A/B en bypass reste à niveau proche.

**À auditionner sur de vraies prises** : les deux SM7B sur un vrai SM7B (aucune prise identifiée comme telle) ; DI Bass, Pad et le contrôle 808 sinus (matériau synthétique) ; Snare (caisse claire filtrée en passe-haut) ; Bass · Clear the Vocal (basse filtrée en passe-bas) ; Doubles · Make Room avec un vrai lead ; les trois Mix Bus sur des mixes finis ; R&B Intimate sur une voix avec de vraies respirations proches.

## 11. Taille de l'interface (zoom)

Bouton à deux flèches en haut à droite de l'en-tête, infobulle « Taille de l’interface ». Il ouvre un menu de 3 niveaux : 75 %, 100 % et 125 %. 100 % correspond à 980 × 660 ; 75 % donne 735 × 495 et 125 % donne 1225 × 825. Chaque taille est recalculée depuis la référence, donc n'importe quelle suite de changements retombe sur ces dimensions. Le redimensionnement libre par le coin est retiré : la taille vient seulement de ce menu.
- La coche suit la taille réelle de l'éditeur. Survoler une ligne la colore sans rien appliquer ; un clic applique le zoom et ferme le menu. Échap et un clic à l'extérieur ferment le menu.
- Un niveau qui ne tient pas dans la zone utile de l'écran du plugin (avec 40 px pour la barre de titre de l'hôte) est grisé.
- Le zoom est une préférence globale, indépendante des presets et des sessions, stockée dans `~/Library/Application Support/Swell Audio/Swell Balance.settings` (clé `uiZoom`). Elle n'est écrite qu'après application effective de la taille, et seulement sur le thread de l'interface. Si le niveau mémorisé ne tient plus sur l'écran, l'éditeur ouvre au plus grand niveau qui tient, sans modifier la préférence.
- Le test : `SwellBalancePresetTests zoom <report> <music.wav>` rejoue le scénario dans une vraie fenêtre, avec l'audio traité sur un autre thread.

## 12. Tutoriel de prise en main

`Source/ui/TutorialOverlay` est une couche au-dessus de l'éditeur qui ne capte aucun clic : seules la bulle et la carte de bienvenue reçoivent la souris, donc le plugin reste utilisable et l'hôte continue de jouer pendant le parcours. Textes en anglais, comme le reste de l'interface (aucun système de langue).
- **Première ouverture** : carte « Welcome to Swell Balance. Learn how to balance your first track in four steps. » avec Start / Skip.
- **Les 4 étapes** :
  1. Amount, bulle à droite du potard (le graphe reste visible).
  2. Le point 2 et les contrôles Low Mids. La consigne décrit les gestes réels : glisser verticalement pour la préférence, horizontalement pour la fréquence, double-clic pour réinitialiser.
  3. Delta. Si Delta a été activé pendant cette étape et qu'on la quitte (Next, Back ou Quit), le mode d'écoute d'avant est rétabli.
  4. Nom du preset, avec l'astuce SM7B si ces presets sont présents. Banque ouverte, la bulle se place dans le panneau de détail, sous le texte de description.
- **Sans effet sur le son** : le parcours ne charge aucun preset et ne touche ni Amount ni aucun autre paramètre.
- **Préférences** : Skip et Finish écrivent `tutorialDone` dans `Swell Balance.settings`, le fichier partagé par VST3 et AU. Quit ne mémorise rien. La roue dentée (en-tête, à gauche du zoom) contient la version et « Replay tutorial », qui démarre directement à l'étape 1.
- **Test** : `SwellBalancePresetTests tutorial <report> <music.wav> <outdir>` parcourt les 4 étapes à 75, 100 et 125 %, banque ouverte avec les 24 presets, vérifie la restauration de Delta et le scénario Skip → deuxième instance → relance, avec l'audio traité sur un autre thread.

## 13. Changement de Quality sans trou

Avant : un changement de Quality (y compris en chargeant un preset qui en change) faisait un fondu de sortie, coupait le son le temps que la nouvelle taille de FFT se remplisse, puis faisait un fondu d'entrée. Cela donnait environ 0,1 s de silence par changement, soit 18 blocs muets sur un parcours des 24 presets pendant la lecture.

Maintenant (`BalanceEngine`) : le nouveau moteur tourne en parallèle pendant sa latence plus deux trames, pendant qu'on entend encore l'ancien. La sortie passe ensuite de l'un à l'autre par un fondu enchaîné en cosinus de 1024 échantillons. Chaque côté garde son propre alignement de latence pour le dry, Delta, Detector et le bypass, et la latence signalée à l'hôte change à la fin du fondu. Revenir à la Quality en cours annule le changement ; en demander une troisième relance le préchauffage.

Mesuré : aucune fenêtre de 10 ms en trou sur la séquence de changements 1 → 2 → 0 → 1 (test `Quality switch (gapless)`). Le point le plus bas est le même que sans changement. À Amount 0, la sortie reste transparente et alignée (résidu −144 dBFS), et le parcours des 24 presets pendant la lecture ne donne plus aucun bloc muet. Pendant la transition, deux moteurs tournent : le coût CPU double brièvement, sur une base d'environ 0,3 % d'un cœur.

## 14. Interface v2 (mockup, 16:9)

- Design space 1040 x 585, scaled as a whole; zoom 75 / 100 / 125 % = 780 x 439, 1040 x 585, 1300 x 731.
- Header: S mark of the real logo (`swell_logo.png`, columns 0-351) + "Balance"; centred preset selector (opens the bank) with previous / next arrows; gear (Replay tutorial, Interface size submenu) and zoom (corner brackets).
- Graph: navy plot, input spectrum in slate blue, correction really applied by the DSP as a thin cyan line, 0 dB reference. One log mapping (`xForHz`) for the curve, the four points, the grid and the labels 50 / 200 / 1k / 5k / 20k. Points = white rings at (band frequency, preference x 0.8 dB); hover or drag shows "frequency · gain" right beside the point. A point sits at its target, the cyan line shows what is actually applied, so they only coincide when the material calls for it.
- Bottom: Amount (big arc knob, value always shown), Attack / Release / Mix (thin arcs, value in the centre on hover and while adjusting), "•••" advanced panel, power button = `bypass` parameter (cyan = processing).
- "•••" panel (over the graph, Escape or Close): per-band On / Solo / preference / frequency, Squash + Squash Cal, external sidechain, Listen Off / Detector / Delta, A / B / A > B, Quality, Stereo, Wet Trim, Output.
- Parameter IDs, automation, presets and session state are unchanged: only the editor changed.
- Tour: step 2 outlines point 2 only; step 3 outlines "•••" until the panel is open, then Delta.
