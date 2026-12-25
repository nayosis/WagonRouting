# Wagon Routing : guide de développement

Mod Satisfactory (SML 3.12.1, C++) qui envoie chaque wagon de fret au quai de son choix, par train et par gare,
y compris plusieurs wagons à la suite sur le même quai. Compatible serveur dédié : toute la logique tourne côté serveur.

**État : version 1.1.3.** Grues essayées en solo, en déchargement (1.1.2) ; restent le chargement, le serveur dédié et une grue
prêtée après avoir servi son propre quai. Le reste est testé en solo et sur serveur dédié (1.0.0).

## Interface

Locomotive → horaire → réglages d'un arrêt : la section « Wagons à cet arrêt » montre une ligne par wagon, avec son
contenu et un bouton par quai (`Auto`, `Quai 1`, `Quai 2`…, `Aucun`). Un clic est appliqué tout de suite : les boutons
Enregistrer et Annuler de la fenêtre ne concernent que les réglages du jeu.

- Les règles sont liées au nom du train et au nom de la gare : renommer l'un des deux les fait perdre, deux trains du
  même nom les partagent, et deux arrêts à la même gare aussi.
- Le wagon 1 est le plus proche de la locomotive de tête. Un train avec une locomotive à chaque bout peut accoster dans
  l'autre sens : ses wagons sont alors numérotés à l'envers.
- Le serveur calcule tout et l'envoie au joueur : l'interface est prévue pour le serveur dédié (mod installé des deux côtés).

## Affichage des transferts

Visible par chaque joueur qui a le mod. Les transferts eux-mêmes ne changent pas : durées, quantités et ordre restent ceux du jeu.

- Un wagon servi par le quai d'en face garde exactement l'affichage du jeu.
- Un wagon dévié est servi par la grue du quai devant lequel il est arrêté. La grue du quai choisi ne bouge pas. Quand un
  quai sert plusieurs wagons, leurs grues bougent donc l'une après l'autre.
- Sans quai de fret du même type (solide ou fluide) en face du wagon, aucune grue ne bouge et le transfert se fait quand même.

Avant chaque image, l'animation d'une grue recopie l'état de son quai (`FAnimInstanceProxyTrainDocking::PreUpdate`). Pour la
grue d'en face, `WRTransferVisuals` y met l'état du quai qui transfère, le temps de cet appel. Tout vient de champs que le jeu
réplique déjà : le serveur dédié n'a rien à faire. Le conteneur que la grue porte est une copie de celui du quai qui transfère.

Cinq secondes après un transfert, le jeu remplace la grue par un modèle fixe (`SkeletalMeshProxy`). Le mod la remet en place
tant qu'elle travaille : pour le wagon suivant du même quai, ou quand elle est prêtée.

## Solide et fluide

Un wagon plein ne peut aller que vers un quai du même type. L'interface grise les autres, et une règle devenue
impossible est ignorée à l'accostage. Un wagon vide peut aller vers les deux.

## Ce que fait le mod

- Une table par couple (train, gare), réglée par l'interface ou par commande de chat, gardée sur le serveur et enregistrée avec la partie.
- À l'accostage, si le train a une table pour cette gare, le mod remplace `DockVehiclesToPlatforms` :
  - il parcourt les quais depuis la sortie de la gare (quai 1 = collé à la gare) ;
  - il numérote les wagons de fret depuis la locomotive qui accoste (wagon 1 = le plus proche, les locomotives ne comptent pas) ;
  - chaque wagon va au quai de sa règle, ou au quai d'en face s'il est en `auto`, ou nulle part s'il est en `aucun` ;
  - chaque quai sert sa file wagon par wagon : quand un quai a fini, le mod lui donne le wagon suivant au lieu de prévenir la gare.
- Sans table, le jeu garde son comportement normal.

## Commande de chat

```
/wr set "<train>" "<gare>" <wagon> <quai|auto|none>
/wr show "<train>" "<gare>"
/wr clear "<train>" "<gare>"
/wr list
```

Les noms ne tiennent pas compte des majuscules. Mettez-les entre guillemets s'ils contiennent des espaces.

Exemple (train 1 à la gare B, wagons 1 et 2 sur le quai 2) :

```
/wr set "Train 1" "Gare B" 1 2
/wr set "Train 1" "Gare B" 2 2
```

## Installer l'environnement

Suivre la [documentation SML](https://docs.ficsit.app/satisfactory-modding/latest/index.html) :
Visual Studio 2022, l'éditeur Unreal Engine de la communauté, le Starter Project SML 3.12 et Satisfactory Mod Manager.

1. Copier ce dossier dans `SatisfactoryModLoader/Mods/WagonRouting`.
2. Regénérer les fichiers du projet Visual Studio, compiler `Development Editor`, ouvrir l'éditeur.
3. Le Blueprint `Content/RootGameWorl_WagonRouting` (parent `WRGameWorldModule`, **Root Module** coché) enregistre le
   sous-système et la commande `/wr`. Son nom est sans importance : ne pas en créer un second.
4. Alpakit : cocher WagonRouting, cibles Windows (et Windows Server ou Linux Server pour le serveur dédié), puis empaqueter.

## Test n° 1 (le point qui décide du projet)

Partie solo locale :

1. Gare `B`, quai 1 vide (ou de fret en déchargement sans sortie), quai 2 de fret en **déchargement** relié à un conteneur.
2. Train `T1` : 1 locomotive, 2 wagons pleins de minerai. Horaire : arrêt à `B`.
3. `/wr set "T1" "B" 1 2` puis `/wr set "T1" "B" 2 aucun`.
4. Attendu : le wagon 1 se vide dans le conteneur par le quai 2, le wagon 2 reste plein, le train repart.

Test n° 2 : `/wr set "T1" "B" 2 2` : les deux wagons se vident l'un après l'autre par le quai 2 (environ 56 s d'arrêt).

Test n° 3 : refaire les tests 1 et 2 sur le serveur dédié avec un joueur connecté.

Test n° 4 (interface) : régler les mêmes règles depuis les réglages de l'arrêt, vérifier avec `/wr list`, rouvrir la
fenêtre (les choix doivent être gardés), puis cliquer sur « Tout en auto » (`/wr list` doit être vide).

Test n° 5 (sauvegarde) : régler des wagons, enregistrer la partie, revenir au menu, la recharger : les choix doivent être
gardés dans l'interface et dans `/wr list`. Remettre « Tout en auto », enregistrer, recharger : `/wr list` doit être vide.

Test n° 6 (grues) : wagon 1 vers le quai 2 et wagon 2 vers le quai 2. La grue du quai 1 doit bouger pour le wagon 1, puis
celle du quai 2 pour le wagon 2. Essayer aussi en chargement, puis sur le serveur dédié. Pour chaque wagon dévié, le journal dit
« Grue de … prêtée à … », puis « rendue » avec le déplacement mesuré de son attache : 0 cm veut dire qu'elle n'a pas bougé.

Les journaux sont dans `FactoryGame.log` (catégorie `LogWagonRouting`) : ils listent les quais trouvés,
la numérotation des wagons et le plan de chaque accostage.

## Ce qui n'est pas encore fait

- Reprise d'un accostage en cours : si la partie est enregistrée pendant qu'un quai sert plusieurs wagons, ceux qui
  attendaient leur tour ne sont pas servis après le chargement ; ils le seront au passage suivant.
- Limite de temps par wagon (règle « charger complètement ») et délai de sécurité de l'accostage.

## Langue

Les textes sont en français si le jeu est en français, en anglais sinon (`WRText.h`). Les réponses de `/wr` viennent du
serveur : elles suivent sa langue.

## Publier une version

1. Augmenter `VersionName` et `SemVersion` dans `WagonRouting.uplugin`, ajouter la version à `docs/ficsit/changelog.md`.
2. Alpakit Release (pas Alpakit Dev) : cibles Windows, Windows Server et Linux Server.
3. Envoyer `Saved/ArchivedPlugins/WagonRouting/WagonRouting.zip` sur la page du mod, sur ficsit.app.

Les textes de la page sont dans `docs/ficsit/`.
