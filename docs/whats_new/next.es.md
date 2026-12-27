<!-- Las novedades de la próxima versión, para los jugadores (tools/release/whats_new.py).
-->

## Mejoras

- La resolución 3D se queda en Ajustada a la ventana (predeterminada) mientras bajarla no ayude de verdad: si el juego va demasiado lento, Silver Dawn la baja un paso, y ahora deshace ese paso si el juego no se vuelve más rápido. Si Silver Dawn te la había bajado (por ejemplo a 2x), vuelve una vez a Ajustada a la ventana; un valor que elegiste tú se mantiene.
- La música mantiene un ritmo más estable: si el sonido se corta porque los fotogramas llegan tarde, Silver Dawn tiene preparado un poco más de sonido para que no vuelva a pasar.
- El registro ahora indica, cada minuto, a qué velocidad sonó el sonido del juego y cuántas veces se cortó, para poder comprobar un aviso sobre la música.

## Corregido

- Pantalla completa en el primer inicio: la imagen ahora llena la pantalla enseguida; ya no hace falta desactivar y volver a activar la pantalla completa (F11).
- Mods: Silver Dawn ahora ejecuta siempre el código modificado de un mod. Antes, algunos cambios podían seguir ejecutando el código del juego original, lo que podía colgar el juego con jefes propios, retratos que hablan o Psinergías nuevas.
