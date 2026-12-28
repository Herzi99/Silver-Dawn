<!-- Las novedades de la próxima versión, para los jugadores (tools/release/whats_new.py).
-->

## Nuevo

- PC portátiles: en una Steam Deck, ROG Ally o Ally X, Legion Go o MSI Claw los ajustes recomendados son más ligeros (3D a 2x, o 1x con una gráfica débil, sin MSAA, la frecuencia de imagen Original, hilos de trabajo activados, pantalla completa en la pantalla del dispositivo); el registro nombra el dispositivo encontrado. Los ajustes que elegiste se quedan como están.
- Cuando tu ordenador no puede mantener el juego a velocidad completa durante medio minuto (sin contar el avance rápido, las pausas, las cargas ni el primer minuto), el juego lo dice una vez por inicio: la música se estira entonces. Su botón Usar ajustes más ligeros muestra qué ajustes cambiaría y solo los cambia tras tu sí, sin reiniciar (hilos de trabajo en el próximo inicio). Ajustes, Gráficos, Aviso cuando el juego va lento lo desactiva. Escape o el botón Guide de un mando detiene el juego y deja elegir sus botones con las flechas o la cruceta (Intro o A confirma, Escape o B cierra).
- Copias de seguridad de tu partida: antes de que el juego guarde encima de tu partida, la anterior se guarda con fecha y hora. Copias de seguridad... en la página Jugar muestra las diez últimas del juego elegido (el original y cada mod tienen las suyas), con nombre, nivel y tiempo de juego, y restaura una tras preguntar; tu partida de ese momento se guarda antes como copia. No mientras el juego se ejecuta.
- Capturas de pantalla: F4 guarda la imagen de la ventana tal como se ve, como archivo PNG con la fecha y la hora en el nombre, en la carpeta screenshots de tus datos, y muestra Imagen guardada. La tecla (o un botón del mando) se cambia en Ajustes, Controles, donde un botón también abre la carpeta.
- Grabar un vídeo: F8 inicia un vídeo de la ventana con el sonido del juego, F8 otra vez lo guarda en la carpeta de vídeos (un archivo WebM que Discord y los navegadores reproducen), y un mensaje abre la carpeta. Un punto rojo indica la grabación; la calidad y la duración máxima (5 minutos) están en Ajustes, Vídeos, y la tecla se cambia en Ajustes, Controles.
- El compilador (unos 95 MB) y, en Windows sin Python, Python se descargan una vez y se guardan; la próxima preparación no descarga nada.
- Silver Dusk 0.2.15: con la opción de apertura después del final activada, el Muro Infinito queda a plena luz tras los créditos, sin rayos ni combates aleatorios; el mar frente a él queda libre de hielo.

## Mejorado

- Primer inicio: una página breve antes de la instalación pregunta cómo mostrar el juego, en ventana o a pantalla completa (en un ordenador de sobremesa se propone la ventana, la pantalla completa solo en un portátil de juego), y la calidad, Bonita, Equilibrada o Rápida (propuesta según la tarjeta gráfica y el dispositivo encontrado). Un ordenador de sobremesa ya no empieza a pantalla completa la primera vez. Ambos se cambian luego en Ajustes; un archivo de ajustes existente nunca se modifica por esto.
- Los botones del mando se muestran como vienen impresos en tu mando: A, B, X e Y en Xbox y la mayoría de mandos, las cuatro formas en PlayStation, la disposición de Nintendo (A a la derecha, B abajo) y la propia de la Steam Deck, en Ajustes, Controles y en las indicaciones del lanzador. Los símbolos los dibuja el propio Silver Dawn. Si lo último usado es un mando, la indicación del lanzador nombra su botón Start, que ahora abre los ajustes como Escape; con el teclado siguen los nombres de las teclas como antes.
- Fondos suavizados (Ajustes, Gráficos, activado por defecto): los cielos, paisajes lejanos, suelos y fondos de combate ya no muestran grandes bloques con alta resolución 3D. Se hacen cuatro veces más grandes y suaves mientras se juega, a partir de tu propia ROM; los personajes, el texto y los menús se quedan como están.
- Las copias de las partidas antes de una actualización incluyen los enemigos combatidos y los récords de entrenamiento, llevan el nombre de la versión desde la que se actualiza y solo se guardan las 10 últimas.
- Los errores y avisos (una partida que no se puede leer ni escribir, el juego que se detiene, la pregunta antes de salir sin haber guardado) aparecen ahora con el aspecto propio de Silver Dawn, dentro de su ventana: una tarjeta de pergamino sobre el juego oscurecido, que se maneja con el ratón, el teclado o un mando, sin salir de la pantalla completa. Cuando el juego se detiene, la tarjeta ofrece Informar de un problema y Abrir la carpeta de registros.

## Corregido

- Una nota larga al pie de la ventana del juego (como la de los ajustes elegidos para este ordenador) ahora pasa a varias líneas en lugar de salirse del borde de la ventana.
- Un mod que solo cambia datos ya no comparte la partida del original: tiene la suya, creada la primera vez como copia, y la del original queda como estaba.
- El contador de Djinn de la columna lateral y el seguimiento de Djinn del menú no contaban los Djinn que llegan con un miembro que se une (los de Rief, Amiti, Eoleo, Sveta e Himi): ahora cuentan todos los Djinn del grupo, como el propio menú de Djinn del juego, igual con ambas versiones.
