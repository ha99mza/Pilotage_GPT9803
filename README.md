# Pilotage GPT-9803

Application industrielle pour piloter un testeur électrique **GW Instek GPT-9803** depuis
un poste Linux à écran tactile 1024 × 600. L'opérateur scanne l'ID de l'objet, démarre
l'essai et lit le verdict. L'application enregistre les relevés de tension pendant
l'essai, puis transmet le dossier de l'essai au cloud en JSON.

C++17 · Qt 6 (QML, Quick Controls, SerialPort, SQL/SQLite, Network, D-Bus) · CMake.

---

## 1. Architecture

| Module | Fichiers | Rôle |
|---|---|---|
| Communication série | `src/serial/` | `SerialTransport` (QSerialPort, 8N1 sans contrôle de flux), `PortCatalog` (ports + `/dev/serial/by-id`), `ScpiChannel` (une requête à la fois, réassemblage, délais, priorités) |
| Protocole | `src/protocol/` | Commandes ASCII terminées par CR+LF, décodage de `*IDN?`, `FUNC:TEST?` et `MEAS?`/`MEAS<n>?` |
| Liaison testeur | `src/device/TesterLink` | Ouverture, identification, détection de perte, réouverture (envoie uniquement `*IDN?`) |
| Gestion d'un essai | `src/test/` | `TestController` (machine d'états, relevés, arrêt, finalisation) et `VerdictEvaluator` (règles pures) |
| Stockage | `src/storage/Database` | SQLite (WAL, `synchronous=FULL`), schéma créé automatiquement, reprise après coupure |
| Cloud | `src/cloud/` | `RecordSerializer` (JSON), `CloudClient` (HTTPS POST), `SyncManager` (file persistante, délai croissant) |
| Wi-Fi | `src/wifi/` | `nmcli` en liste d'arguments pour la recherche, D-Bus NetworkManager pour la connexion |
| Réglages | `src/settings/AppSettings` | QSettings (INI) : profils USB et RS-232 séparés, programme, cloud |
| Présentation | `src/ui/`, `app/qml/` | Contrôleurs exposés au QML, trois écrans tactiles |
| Simulateur | `simulator/` | Modèle du GPT-9803, transport en mémoire, exécutable PTY / port série |
| Tests | `tests/` | 8 suites Qt Test et un test de chargement QML |

Aucune classe métier ne dépend du QML. Le contrôleur d'essai ne connaît que l'interface
`Transport` : les tests et le mode `--simulator` lui fournissent un transport en mémoire.

### Déroulement d'un essai

```
ID validé (Entrée du scanner ou « Valider »)
  └─ « Démarrer » → requestStart(source)          ← point d'entrée unique (futur relais)
       1. contrôles : ID valide, GPT-9803 identifié, aucun essai actif, écriture locale OK
       2. testId = UUID ; enregistrement SQLite (STARTING) ; ID verrouillé
       3. FUNC:TEST?  → le testeur doit être au repos, sinon refus
       4. MEAS? / MEAS<n>? → résultats déjà présents (ne seront jamais attribués à cet essai)
       5. FUNC:TEST ON (une seule fois, jamais renvoyé)
       6. FUNC:TEST?  → confirmation ; sans réponse : « Vérification de l'état »
  └─ chaque seconde (horloge monotone) : 1 relevé MEAS + 1 FUNC:TEST? au plus
  └─ fin détectée par FUNC:TEST? = OFF → relecture des étapes → verdict
       → résultat + mise en file d'envoi dans une même transaction SQLite
```

---

## 2. Prérequis (Linux)

Qt 6.2 minimum : Ubuntu 22.04 (Qt 6.2.4), Debian 12 / Ubuntu 24.04 (Qt 6.4).
Compilé et testé avec Qt 6.11 ; Qt 6.2 et 6.4 restent à vérifier sur la cible.

Debian 12 / Ubuntu 24.04 :

```bash
sudo apt install build-essential cmake ninja-build \
    qt6-base-dev qt6-declarative-dev qt6-serialport-dev libqt6sql6-sqlite \
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
    qml6-module-qtquick-window qml6-module-qtqml-workerscript qml6-module-qtquick-templates \
    network-manager
```

Ubuntu 22.04 : mêmes paquets, plus `libgl1-mesa-dev`. Si `qt6-serialport-dev` est
introuvable, le paquet s'appelle `libqt6serialport6-dev` (`apt-cache search qt6 | grep -i serial`).

## 3. Compilation et tests

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cd build && ctest --output-on-failure      # environ 1 minute
```

Options CMake : `-DGPT_BUILD_TESTS=OFF`, `-DGPT_BUILD_SIMULATOR=OFF`.
Installation : `sudo cmake --install build` (installe `gpt9803-pilot` et `gpt9803-sim` dans `bin/`).

## 4. Installation du poste

1. **Accès au port série** : `sudo usermod -aG dialout <operateur>` (puis se reconnecter).
2. **ModemManager** sonde les ports `ttyACM` au branchement et peut les occuper : copier
   `config/99-gpt9803-serial.rules` dans `/etc/udev/rules.d/` après avoir remplacé les
   identifiants USB (relevés avec `udevadm info -a -n /dev/ttyACM0`), ou désactiver
   ModemManager s'il est inutile.
3. **Wi-Fi** : copier `config/50-gpt9803-wifi.rules` dans `/etc/polkit-1/rules.d/` et
   placer l'opérateur dans le groupe `gpt9803`. La règle n'accorde que la recherche Wi-Fi,
   le contrôle réseau et la création de connexion. Les mots de passe sont stockés par
   NetworkManager.
4. **Réglages** : copier `config/gpt9803-pilot.example.ini` vers
   `~/.config/Gpt9803Pilot/gpt9803-pilot.ini` et l'adapter (ou passer `--config`).
5. **Clavier virtuel** pour la saisie tactile des réglages : installer un clavier
   système (par exemple `squeekboard` ou `onboard`), ou le module Qt Virtual Keyboard
   et lancer avec `QT_IM_MODULE=qtvirtualkeyboard`. L'écran Test n'en a pas besoin :
   le scanner HID se comporte comme un clavier.
6. **Lancement en kiosque** : `gpt9803-pilot --fullscreen` dans la session de
   l'opérateur (démarrage automatique de la session graphique).

Options de lancement :

| Option | Effet |
|---|---|
| `--fullscreen` | Plein écran |
| `--config <fichier>` | Fichier de réglages INI |
| `--db <fichier>` | Base SQLite (sinon `~/.local/share/Gpt9803Pilot/gpt9803-pilot/gpt9803.sqlite`) |
| `--simulator [--sim-mode AUTO --sim-steps "ACW:1000:5:PASS,IR:500:3:PASS"]` | Testeur simulé intégré, aucun port ouvert |
| `--smoke-test` | Charge l'interface puis quitte (test automatique) |
| `--screenshots DOSSIER` | Avec `--simulator` : déroule un essai type et enregistre une capture PNG de chaque écran dans DOSSIER, puis quitte |

Pour diagnostiquer : `QT_LOGGING_RULES="gpt.*=true" gpt9803-pilot`
(catégories `gpt.serial`, `gpt.scpi`, `gpt.link`, `gpt.test`, `gpt.db`, `gpt.cloud`, `gpt.sync`, `gpt.wifi`).
Les identifiants d'authentification ne sont jamais journalisés.

---

## 5. Utilisation

### Écran Test
- Le champ **ID de l'objet** garde le focus. Le scanner tape l'ID puis Entrée : l'ID est
  **validé** (cadre vert, « ID prêt ») mais l'essai **ne démarre pas**. Les boutons ne
  prennent jamais le focus clavier : la touche Entrée ne peut pas démarrer un essai.
- L'ID est traité comme une chaîne : `00051487` reste `00051487`.
- **Démarrer** est actif si l'ID est validé, le GPT-9803 identifié, aucun essai actif et
  l'écriture locale disponible. Sinon, la raison est affichée sous les boutons.
- Pendant l'essai : temps écoulé, dernière tension (mesurée, valeur finale ou consigne,
  avec son ancienneté si elle date de plus de 1,5 s), étape, état de communication,
  relevés manquants et courbe en direct.
- **Arrêter** affiche « Arrêt demandé » jusqu'à confirmation (`FUNC:TEST?` = OFF).
- Liaison perdue : bandeau rouge « État du testeur inconnu : utiliser le bouton STOP
  physique du GPT-9803 ». Si la liaison revient, l'essai reprend son suivi (sans
  relance). Sinon, après le STOP physique, « clore l'essai » l'enregistre en `ABORTED`.
- Programme en **HOLD** : bandeau orange. L'application n'envoie rien : le passage à
  l'étape suivante se fait sur le testeur.
- Après l'essai : verdict, statut, résultats par étape et état d'envoi. L'objet suivant
  peut être testé immédiatement, même si des envois cloud sont en attente.

### Écran Historique
Recherche par ID d'objet (scan possible), liste des essais (date, programme, verdict,
état d'envoi), détail avec résultats par étape et courbe horodatée. Les relevés
manquants interrompent la courbe et sont marqués en rouge sous l'axe. Un bouton relance
l'envoi d'un essai en attente ou en erreur.

### Écran Réglages
- **Testeur** : USB ou RS-232, liste actualisable des ports (chemins `/dev/serial/by-id/`
  proposés en premier, marqués « stable »), saisie manuelle, débit (115200 fixe en USB ;
  9600 à 115200 en RS-232), rappel du réglage UTILITY → INTER sur le testeur.
  « Tester la connexion » envoie uniquement `*IDN?` et affiche modèle, numéro de série et
  firmware. « Enregistrer et utiliser » mémorise le profil, ferme l'ancien port, ouvre le
  nouveau et vérifie l'identité. Ces deux actions sont bloquées pendant un essai ou si
  l'état du testeur est inconnu.
  Choisir **RS-232** pour un adaptateur USB–RS-232 branché sur la prise RS-232 du
  testeur, même si le côté PC est en USB.
- **Programme** : MANU ou AUTO, référence du programme (ex. `003`, source
  `OPERATOR_CONFIG`) et étapes attendues (ex. `1,2`) dans deux champs distincts.
- **Cloud** : activation, URL HTTPS, authentification (aucune, Bearer, en-tête
  personnalisé), secret masqué jamais réaffiché, état de la file.
- **Wi-Fi** : recherche, choix du SSID, mot de passe masqué, connexion, réseau actif.

Le bandeau supérieur affiche **séparément** l'état du GPT-9803, du Wi-Fi et du cloud.

---

## 6. Protocole et règles

- Mêmes commandes en USB et RS-232, terminées par **CR+LF (0D 0A)** : `*IDN?`,
  `FUNC:TEST ON`, `FUNC:TEST OFF`, `FUNC:TEST?`, `MEAS?`, `MEAS<n>?`.
- Une seule requête avec réponse à la fois. Délais bornés (relevé 800 ms, commande
  1,5 s). Après un délai dépassé, les lignes reçues pendant 250 ms sont écartées (réponse
  tardive) et chaque réponse est validée par sa forme attendue.
- L'arrêt est en priorité haute : il passe devant les relevés en attente, qui sont annulés.
- Un relevé est planifié chaque seconde sur l'horloge monotone. Si le précédent n'est
  pas terminé, le point est enregistré `SKIPPED` sans nouvel envoi. Il n'y a donc jamais
  d'accumulation.
- Qualité d'un point : `VALID` (tension mesurée), `UNAVAILABLE` (réponse sans mesure ;
  consigne éventuelle dans `setpointV`), `FINAL` (valeur accompagnant un verdict, dans
  `finalVoltageV`), `STALE` (résultat antérieur à l'essai), `TIMEOUT`, `SKIPPED`,
  `INVALID`, `DISCONNECTED`. Dans tous les cas sauf `VALID`, `voltageV = null`. Les
  réponses brutes sont conservées (relevés, résultats et journal `traffic`).
- **Attribution des résultats** : un résultat n'est retenu que si l'exécution a été
  confirmée (`FUNC:TEST?` en cours, ou mesure « en cours ») et s'il diffère du résultat
  lu avant le démarrage, ou si l'étape a été vue en cours pendant l'essai.
- **Verdict** (séparé du statut) : `FAIL` si une étape attribuable a un FAIL confirmé ;
  `PASS` si toutes les étapes attendues ont un PASS confirmé ; sinon aucun verdict.
  Statuts : `COMPLETED`, `STOPPED`, `ABORTED`, `INCOMPLETE`, `INTERRUPTED`, `NOT_STARTED`.
- Une reconnexion n'envoie que `*IDN?` et `FUNC:TEST?` : jamais de relance d'essai.

### JSON envoyé

`POST <url>` avec les en-têtes `Content-Type: application/json` et
`Idempotency-Key: <testId>`, plus l'authentification configurée :

```json
{
  "schemaVersion": 1,
  "testId": "7b47e13a-d437-4a48-a3b1-887b17598fcd",
  "objectId": "00051487",
  "testerModel": "GPT-9803", "testerSerial": "…", "testerFirmware": "…",
  "connectionMode": "RS232",
  "mode": "AUTO", "programId": "003", "programSource": "OPERATOR_CONFIG",
  "expectedSteps": [1, 2],
  "startedAt": "2026-12-11T15:04:10.120Z", "finishedAt": "2026-12-11T15:04:22.480Z",
  "status": "COMPLETED", "verdict": "PASS", "runConfirmed": true, "note": null,
  "steps": [
    { "step": 1, "type": "ACW", "verdict": "PASS", "attributable": true,
      "finalVoltageV": 1000.0, "currentMilliA": 0.05, "resistanceMOhm": null,
      "testTimeS": 3.0, "raw": "ACW, PASS, 1.000kV, 0.050mA, T=003.0S" }
  ],
  "samples": [
    { "elapsedMs": 1003, "timestamp": "2026-12-11T15:04:11.123Z", "step": 1,
      "voltageV": 980.0, "currentMilliA": 0.049, "quality": "VALID" },
    { "elapsedMs": 2001, "timestamp": "2026-12-11T15:04:12.121Z", "step": 1,
      "voltageV": null, "quality": "TIMEOUT" }
  ]
}
```

En MANU, le résultat unique a `"step": null`. `verdict` vaut `null` en l'absence de
verdict. Accusé de réception : HTTP 2xx (si le corps contient un `testId`, il doit
correspondre), ou 409 (essai déjà reçu, dédupliqué). Les codes 408, 425 et 429, les 5xx
et les erreurs réseau sont retentés avec un délai croissant (5 s doublé jusqu'à 15 min,
`Retry-After` respecté). Les autres 4xx passent en « Erreur d'envoi » et sont retentés
après modification de la configuration ou sur demande. **Ce format et cette
interprétation sont à ajuster au contrat de l'API** (`RecordSerializer`, `CloudClient`).

---

## 7. Simulateur

**Intégré** (démonstration sur n'importe quel poste, sans port série) :

```bash
gpt9803-pilot --simulator --sim-mode AUTO --sim-steps "ACW:1000:5:PASS:HOLD,IR:500:3:PASS"
```

**Autonome sur pseudo-terminal** (Linux) : l'application ouvre un vrai port via QSerialPort.

```bash
gpt9803-sim --pty --link /tmp/gpt9803 --mode AUTO --steps "ACW:1000:5:PASS,IR:500:3:FAIL" --verbose
# dans Réglages → Testeur : port /tmp/gpt9803 (USB ou RS-232)
```

**Sur un vrai port** (validation RS-232 sans testeur : deux adaptateurs reliés par un
câble null-modem) :

```bash
gpt9803-sim --serial /dev/ttyUSB1 --baud 19200
```

Format des étapes : `TYPE:TENSION_V:DURÉE_S:PASS|FAIL[:HOLD]`. Autres options :
`--keep-results` (pas d'effacement au démarrage), `--accept-lf`, `--fragment N`,
`--delay ms`, `--idn "…"`. Commandes au clavier pendant l'exécution : `status`, `start`
et `stop` (boutons physiques), `mute`/`unmute` (perte de liaison), `delay <ms>`,
`drop <n>`, `fail <étape>`, `pass <étape>`, `quit`.

Par défaut, le simulateur ignore toute commande non terminée par CR+LF.
**Ses formats de réponse sont des hypothèses** (voir § 9).

---

## 8. Validé en simulation

Validé par `ctest` (9 suites, toutes réussies). Compilation et exécution faites avec
Qt 6.11 / MinGW sous Windows, voir la remarque en fin de section.

| Parcours | Test |
|---|---|
| Scan caractère par caractère + Entrée : ID validé, aucun démarrage, zéros initiaux conservés | `tst_session::scanWithEnterValidatesWithoutStarting` |
| IDs invalides, conditions de démarrage (ID, identification, stockage) | `invalidIdsRejected`, `startConditions` |
| Même point d'entrée pour une source « relais » | `relaySourceUsesSameChecks` |
| Enregistrement et verrouillage avant `FUNC:TEST ON`, ordre des commandes, CR+LF | `manuPass` |
| Verdicts MANU PASS / FAIL | `manuPass`, `manuFail` |
| Deux essais du même objet → deux `testId` | `sameObjectTwiceGetsTwoTestIds` |
| AUTO PASS (étapes identifiées), FAIL à l'étape 2, mode MEAS? avec préfixe d'étape | `autoPassStepScan`, `autoFailStep2`, `autoMeasModeReadsStepPrefix` |
| HOLD affiché, aucune avance automatique | `autoHoldWaitsForOperator` |
| Arrêt opérateur, arrêt avant l'envoi du démarrage | `operatorStop`, `stopBeforeStartCommandSendsNothing` |
| Testeur lent : points `TIMEOUT`/`SKIPPED`, `voltageV` nul, pas d'accumulation | `missingSamplesWhenTesterSlow` |
| Perte de liaison : état inconnu, arrêt différé, reprise, jamais de relance | `linkLossShowsUnknownAndNeverRestarts`, `linkLossRecoversAndCompletes` |
| Adaptateur débranché, clôture par l'opérateur | `unpluggedAdapterThenOperatorCloses` |
| Délai au démarrage → vérification de l'état | `startTimeoutVerifiesStateBeforeAnything` |
| Ancien résultat jamais attribué ; testeur occupé → refus | `startIgnoredGivesNoVerdictFromOldResult`, `testerBusyRefusesStart` |
| Coupure de courant : relevés conservés, `INTERRUPTED`, envoi repris | `powerCutKeepsSamplesAndMarksInterrupted`, `tst_database::recoveryAfterPowerCut` |
| Profils USB / RS-232 : 8N1, 115200 en USB, mémorisation séparée, changement de port, blocage pendant un essai ou en état inconnu | `tst_profiles` |
| « Tester la connexion » = `*IDN?` seul ; erreurs port absent / occupé / droits / muet / modèle inattendu | `tst_profiles` |
| Canal : CR+LF, réassemblage, une requête à la fois, réponse tardive écartée, priorité de l'arrêt | `tst_channel` |
| Décodage des réponses (kV, mA, µA, MΩ, GΩ, octet Ω, `>`) | `tst_protocol` |
| Règles de verdict et d'attribution | `tst_verdict` |
| SQLite : schéma, transaction résultat + file, recherche par objet | `tst_database` |
| JSON, `Idempotency-Key`, 503 → nouvel essai, coupure réseau puis reprise, reprise après redémarrage, 409, 400 + relance manuelle, secret absent des journaux, HTTPS obligatoire | `tst_sync` |
| Décodage `nmcli` | `tst_nmcli` |
| Chargement des trois écrans sans avertissement QML | `qml_smoke` |

> Remarque : la compilation et les tests ont été exécutés avec Qt 6.11 (MinGW). Le code
> propre à Linux est soit compilé mais pas exécuté ici (connexion Wi-Fi par D-Bus),
> soit pas compilé du tout ici (pseudo-terminal du simulateur, `#ifdef Q_OS_UNIX`).
> Avant la mise en service, exécuter `ctest` et l'essai de la section 9 sur le poste
> Linux cible.

## 9. À valider sur le GPT-9803 réel

À cocher sur le banc avec `QT_LOGGING_RULES="gpt.*=true"`. Les réponses brutes sont
aussi dans la table `traffic` de la base.

**Communication**
- [ ] USB direct (port arrière, UTILITY → INTER → USB) : nœud créé (`/dev/ttyACM*`), lien `/dev/serial/by-id/`, `*IDN?` à 115200 bauds, ModemManager neutralisé.
- [ ] RS-232 natif et via adaptateur USB–RS-232 (UTILITY → INTER → RS232) : `*IDN?` à chacun des débits 9600 → 115200 ; brochage du câble (droit ou null-modem) ; erreur claire si les débits diffèrent.
- [ ] Terminaison CR+LF acceptée en RS-232 (déjà validée en USB) ; terminaison des **réponses** (CR+LF ou LF seul) ; présence éventuelle d'un écho ou d'un prompt `>`.
- [ ] Le testeur répond-il quelque chose à `FUNC:TEST ON` / `FUNC:TEST OFF` ? (sinon, rien à faire : les lignes non sollicitées sont écartées).
- [ ] Format exact de `*IDN?` (champ modèle `GPT-9803`).
- [ ] Faut-il passer le testeur en mode distant, et la face avant est-elle verrouillée pendant le pilotage ?
- [ ] Retrait du câble USB pendant un essai : l'essai continue-t-il sur le testeur ? Le bouton STOP physique reste-t-il actif ?

**Déroulement et mesures**
- [ ] Réponse de `FUNC:TEST?` en cours, au repos et en HOLD (le parseur accepte `ON`/`OFF`/`HOLD`, `1`/`0`).
- [ ] Contenu de `MEAS?` (MANU) et `MEAS<n>?` (AUTO) **pendant** l'exécution : la tension renvoyée est-elle **mesurée** ou la **consigne** ? Régler `voltageFieldIsMeasured` en conséquence.
- [ ] Jugement affiché pendant l'exécution (`TEST`, `----`, autre ?) et unités réelles (`kV`, `mA`, `MΩ` : codage du symbole Ω).
- [ ] **Identification de l'étape active en AUTO** : `MEAS?` indique-t-il l'étape ? Sinon `MEAS<n>?` de l'étape non commencée renvoie-t-il `----` ou l'ancien résultat ? Choisir `autoLiveQuery` (`STEP_SCAN` ou `MEAS`).
- [ ] Les résultats sont-ils effacés au lancement d'un essai ? Si oui, `acceptIdenticalResults=true` évite qu'un résultat identique à l'essai précédent reste sans verdict.
- [ ] Temps de réponse réel à 9600 bauds : un relevé + un `FUNC:TEST?` par seconde tiennent-ils dans l'intervalle ? Ajuster `[timing]` sinon.
- [ ] Après un FAIL en AUTO, les étapes suivantes renvoient-elles `----` ?
- [ ] Comportement HOLD : comment l'opérateur passe à l'étape suivante, et réponse de `FUNC:TEST?` pendant le HOLD.
- [ ] `FUNC:TEST OFF` arrête-t-il l'essai et quel jugement affiche ensuite `MEAS?` ?
- [ ] Interlock ouvert : `FUNC:TEST ON` ignoré, et l'essai passe bien en « Non démarré ».

**Poste**
- [ ] Scanner USB HID : disposition clavier (AZERTY/QWERTY) cohérente avec les IDs, suffixe Entrée configuré, aucun préfixe.
- [ ] Wi-Fi : recherche, connexion WPA2/WPA3 par D-Bus avec la règle polkit, sans droits root.
- [ ] Cloud : contrat d'API (URL, authentification, accusé de réception, déduplication par `testId`).
- [ ] Coupure d'alimentation réelle pendant un essai : base intacte, essai `INTERRUPTED` au redémarrage.

## 10. Évolution : déclenchement par relais

En V1, seul le bouton « Démarrer » lance un essai. Tout démarrage passe par
`TestController::requestStart(StartSource)`, qui applique les contrôles (ID, état du
testeur, stockage). Le futur détecteur de fermeture de relais appellera
`requestStart(StartSource::RelayContact)` (voir le commentaire dans `app/main.cpp`).
L'intégration matérielle du relais est réservée à cette version future.
