# Interopérabilité native C

Cette page présente uniquement les capacités FFI vérifiées dans la révision
actuelle. Voir [le rapport technique](../../FFI_SYSTEM.md) pour les exemples,
les types ABI, la matrice de compatibilité et les limitations.

Vitte sait appeler une procédure C déclarée avec `extern proc`, lier des
fichiers objets et des bibliothèques natives via `vitte build`, et exporter
explicitement des procédures vers C avec `--export NAME` en construisant une
archive statique ou une bibliothèque dynamique.

Les callbacks, les appels variadiques génériques, le chargement dynamique de
symboles et la génération de bindings depuis les en-têtes C ne sont pas encore
pris en charge. La validation ABI effectuée ici porte sur macOS arm64
uniquement; elle ne constitue pas une garantie multiplateforme.

Une structure simple à deux entiers a été passée par valeur dans les deux
sens sur cette cible, avec vérification C de sa taille, de son alignement et
d'un offset de champ. Vitte ne permet pas encore l'accès général aux champs
d'une structure dans les expressions.
