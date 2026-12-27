<!-- Les nouveautés de la prochaine version, pour les joueurs (tools/release/whats_new.py).
-->

## Améliorations

- La résolution 3D reste sur Adaptée à la fenêtre (par défaut) tant que la baisser n'aide pas vraiment : si le jeu tourne trop lentement, Silver Dawn la baisse d'un cran, et annule maintenant ce cran si le jeu n'en devient pas plus rapide. Si Silver Dawn l'avait baissée pour vous (par exemple à 2x), elle revient une fois sur Adaptée à la fenêtre ; une valeur que vous avez choisie est gardée.
- La musique garde un rythme plus régulier : si le son s'interrompt parce que des images arrivent en retard, Silver Dawn garde un peu plus de son d'avance pour que cela ne se reproduise pas.
- Le journal indique maintenant, pour chaque minute, à quelle vitesse le son du jeu a joué et combien de fois il s'est interrompu, pour pouvoir vérifier un signalement sur la musique.

## Corrigé

- Plein écran au premier démarrage : l'image remplit maintenant l'écran tout de suite ; plus besoin de désactiver puis réactiver le plein écran (F11).
- Mods : Silver Dawn exécute désormais toujours le code modifié d'un mod. Avant, certaines modifications pouvaient encore exécuter le code du jeu d'origine, ce qui pouvait planter avec des boss personnalisés, des portraits qui parlent ou de nouvelles Psynergies.
