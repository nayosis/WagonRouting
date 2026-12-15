# Wagon Routing (prototype)

Mod Satisfactory (SML 3.12.1, C++) qui envoie chaque wagon de fret au quai de son choix, par train et par gare,
y compris plusieurs wagons à la suite sur le même quai. Compatible serveur dédié : toute la logique tourne côté serveur.

**État : prototype non compilé.** Le code a été écrit d'après les en-têtes du jeu publiés avec SML (master, SML 3.12.1),
sans éditeur Unreal sous la main. La première compilation dira ce qu'il faut corriger.

## Ce que fait le prototype

- Une table par couple (train, gare), réglée par commande de chat, gardée en mémoire sur le serveur (pas encore sauvegardée).
- À l'accostage, si le train a une table pour cette gare, le mod remplace `DockVehiclesToPlatforms` :
  - il parcourt les quais depuis la sortie de la gare (quai 1 = collé à la gare) ;
  - il numérote les wagons de fret depuis la locomotive qui accoste (wagon 1 = le plus proche, les locomotives ne comptent pas) ;
  - chaque wagon va au quai de sa règle, ou au quai d'en face s'il est en `auto`, ou nulle part s'il est en `aucun` ;
  - chaque quai sert sa file wagon par wagon : quand un quai a fini, le mod lui donne le wagon suivant au lieu de prévenir la gare.
- Sans table, le jeu garde son comportement normal.

## Commande de chat

```
/wr set "<train>" "<gare>" <wagon> <quai|auto|aucun>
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
3. Dans le navigateur de contenu, dossier `WagonRouting Content` : créer un Blueprint dont la classe parente est
   `WRGameWorldModule`, le nommer `RootGameWorld_WagonRouting`, cocher **Root Module**, enregistrer.
   C'est ce module qui enregistre le sous-système et la commande `/wr`.
4. Alpakit : cocher WagonRouting, cibles Windows (et Windows Server ou Linux Server pour le serveur dédié), puis empaqueter.

## Test n° 1 (le point qui décide du projet)

Partie solo locale :

1. Gare `B`, quai 1 vide (ou de fret en déchargement sans sortie), quai 2 de fret en **déchargement** relié à un conteneur.
2. Train `T1` : 1 locomotive, 2 wagons pleins de minerai. Horaire : arrêt à `B`.
3. `/wr set "T1" "B" 1 2` puis `/wr set "T1" "B" 2 aucun`.
4. Attendu : le wagon 1 se vide dans le conteneur par le quai 2, le wagon 2 reste plein, le train repart.

Test n° 2 : `/wr set "T1" "B" 2 2` : les deux wagons se vident l'un après l'autre par le quai 2 (environ 54 s d'arrêt).

Test n° 3 : refaire les tests 1 et 2 sur le serveur dédié avec un joueur connecté.

Les journaux sont dans `FactoryGame.log` (catégorie `LogWagonRouting`) : ils listent les quais trouvés,
la numérotation des wagons et le plan de chaque accostage.

## Ce qui n'est pas encore fait

- Sauvegarde des tables avec la partie, réplication aux clients.
- Vérification solide / fluide entre wagon et quai.
- Limite de temps par wagon (règle « charger complètement ») et délai de sécurité de l'accostage.
- Interface dans le menu de la gare.
