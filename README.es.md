<div align="center">

[English](README.md) · [Deutsch](README.de.md) · **Español** · [Français](README.fr.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt.md) · [Українська](README.uk.md)

# SWGB Modern

**Juega a Star Wars: Galactic Battlegrounds en Windows y Linux modernos, con pantalla panorámica, 60 fps, texto nítido y zoom.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Instalación](#instalación) · [Funciones](#funciones) · [Rendimiento](#rendimiento) · [Mods](#mods) · [Ayuda](#ayuda) · [Documentación](#documentación)

<img src="docs/img/enhanced.jpg" alt="Una misión de Clone Campaigns en pantalla panorámica con SWGB Modern" width="900">

</div>

<details>
<summary>Ver la misma escena en el juego original</summary>
<br>
<img src="docs/img/original.jpg" alt="La misma misión en la resolución original de 800x600" width="900">
</details>

SWGB Modern funciona con el juego base y con Clone Campaigns, de GOG o de Steam. Necesitas tu propia copia del juego.

## Instalación

1. Descarga `SWGBModern.exe` de la [última versión](../../releases/latest). En Linux, descarga `SWGBModern-linux-x64` y dale permiso de ejecución (`chmod +x SWGBModern-linux-x64`).
2. Ábrelo. Encuentra tu juego automáticamente, aunque también puedes elegir la carpeta tú mismo.
3. Elige tus ajustes y haz clic en **JUGAR**.

Necesitas Windows 10 u 11 de 64 bits, o un Linux de 64 bits. En Linux, el lanzador te ayuda a [preparar Wine](docs/Linux.md). El mod se instala solo la primera vez que haces clic en «Jugar». Inicia siempre el juego desde el lanzador, porque [evita problemas](docs/HowItWorks.md#game-versions) de algunas versiones. Si tienes la versión de GOG y la de Steam, elige una en la lista *Carpeta del juego*. Cada una conserva sus propios ajustes.

El mod solo añade archivos y nunca cambia los del juego. Si ya usas otro `ddraw.dll` o `dsound.dll`, se guarda una copia. Para quitar el mod, haz clic en *Desinstalar* en el lanzador.

<details>
<summary>Ver el lanzador</summary>
<br>
<img src="docs/img/launcher.png" alt="La pestaña «Pantalla» del lanzador (en inglés)" width="700">
</details>

## Funciones

| | Juego original en Windows moderno | Con SWGB Modern |
|---|---|---|
| **Imagen** | Solo 4:3, hasta 1280×1024 | Panorámica, sin bordes o en ventana |
| **Fotogramas por segundo** | 10–20 fps | Hasta 60 fps a la misma velocidad de juego |
| **Uso del procesador** | Un núcleo siempre al 100 % | Casi cero en los menús, un pequeño porcentaje en batalla |
| **Controles de volumen** | Cambian el volumen de Windows | Solo cambian el volumen del juego |
| **Alt+Tab** | Colores incorrectos y cierres inesperados | Funciona, y puede pausar el juego |

### Gráficos
- **Pantalla panorámica de verdad**, con un panel de mando rehecho para la pantalla más ancha.
- **Texto HD** que se vuelve a dibujar a la resolución de tu pantalla.
- **Niebla de guerra suave** en lugar del patrón de cuadros original.
- **Zoom** del 200 % al 60 %, con la rueda del ratón o el teclado. La interfaz mantiene su tamaño.
- **Interfaz grande en 1440p y 4K.** Agranda solo el panel y conserva la vista amplia del mapa.
- **Desplazamiento fluido** a 60 fps, o hasta 165 fps en monitores más rápidos.
- **Cinco filtros para ampliar la imagen**, desde píxeles exactos hasta suavizado. El mod elige el mejor para tu pantalla.
- **Seis renderizadores:** Direct3D 10.1, 11 y 12, Vulkan, OpenGL y software. Si uno no funciona en tu PC, el mod cambia a otro.

<img src="docs/img/detail.jpg" alt="Izquierda: texto original y niebla a cuadros. Derecha: texto HD y niebla suave" width="800">

<details>
<summary>Ver el juego con la vista alejada</summary>
<br>
<img src="docs/img/zoom.jpg" alt="La misma misión con la vista alejada y el panel a su tamaño normal" width="900">
</details>

¿Prefieres el aspecto original? Elige el perfil *Fiel* para tener solo las correcciones de compatibilidad, o *Mejorado* para activar las mejoras visuales. Puedes cambiar cada opción por separado.

¿Quieres dejar el juego o Expanding Fronts tal como es, pero con mejor imagen? Elige *Solo la imagen* en la pestaña «Jugar». Entonces el mod solo dibuja el juego en tu pantalla. Puedes elegirlo por separado para cada versión.

### Sonido y comodidad
- Nuevo motor de audio con mejor sonido. Usa siempre el dispositivo de audio predeterminado de Windows.
- El ratón se queda dentro del juego, en las batallas y en los menús. Alt+Tab o la tecla Windows lo libera.
- Los vídeos de introducción vuelven a funcionar. Si a Windows le falta el códec antiguo, el lanzador puede convertirlos.
- Guardado automático en las partidas de un jugador, y copias cuando guardas encima de una partida existente.
- Lanzador en español, alemán, francés, inglés, polaco, portugués y ucraniano.
- Editor de atajos de teclado en el lanzador.
- Comprobación multijugador que encuentra archivos distintos antes de que la partida se desincronice.
- Elige cuánto mapa ves, lo mismo en cualquier pantalla. En multijugador, puedes dar a todos la misma vista para que un monitor más grande no sea una ventaja.
- Órdenes más rápidas en multijugador: las unidades reaccionan en unos 0,1 segundos en lugar de 0,4.
- Modo opcional de 4 GB de memoria.
- Gestor de mods incluido, compatible con Expanding Fronts.

### Estabilidad
- Si un controlador gráfico hace que el juego se cierre una y otra vez, el mod cambia a otro renderizador.
- Los cambios en el juego se hacen solo en la memoria. Los jugadores con y sin el mod pueden jugar juntos.
- Correcciones de dos errores que podían desincronizar las partidas en red, uno con los gungan y otro en Expanding Fronts.
- Corrección de un cierre inesperado de Expanding Fronts cuando otro jugador entra en tu partida.
- Los volcados de memoria se quedan en tu PC. No se envía nada.

## Rendimiento

La misma misión en 4K, comparada con [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, un wrapper popular para juegos antiguos de DirectDraw. El uso del procesador es el de un solo núcleo.

| | Procesador en los menús | Procesador en batalla | Procesador al desplazar | Tarjeta gráfica | FPS al desplazar |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100 % | 99 % | 98 % | 2 % | 9 |
| cnc-ddraw con su limitador de velocidad | 99 % | 35 % | 34 % | 2 % | 15 |
| **SWGB Modern**, aspecto original | **3 %** | **6 %** | **6 %** | 1 % | 16 |
| **SWGB Modern**, panorámico a 60 fps | **2 %** | **9 %** | **17 %** | 2 % | **53** |
| **SWGB Modern**, todas las mejoras | **1 %** | **12 %** | **21 %** | 3 % | **52** |

cnc-ddraw es compatible con cientos de juegos y también funciona en macOS y en versiones antiguas de Windows. SWGB Modern solo es compatible con este juego, y por eso puede añadir cosas que un wrapper general no puede. Consulta la [comparación completa](docs/Comparison.md) o [cómo se midió](docs/Performance.md).

## Mods

Para añadir un mod, abre la pestaña **Mods**, haz clic en *Añadir un mod...* y elige la carpeta con sus archivos. Si el mod viene comprimido, extráelo primero. Después aparece en la lista de versiones que puedes iniciar.

Cada mod tiene su propia copia completa del juego con partidas guardadas aparte, así que no puede dañar tu juego original ni otros mods. Una copia ocupa unos 0,8 GB más el tamaño del mod. Al quitar un mod, su copia va a la papelera de reciclaje.

El lanzador te avisa si un mod contiene archivos dañados o hechos para Age of Empires II.

**Multijugador:** todos necesitan el mismo *código de reglas*, que aparece en la pestaña «Mods». Es una suma de comprobación de los datos de unidades, IA y mapas. Si los códigos son distintos, la partida se desincronizará.

Para Expanding Fronts, consulta [su propia página](docs/ExpandingFronts.md).

## Ayuda

- **El juego no se inicia.** Inténtalo de nuevo. Después de dos cierres inesperados seguidos, el mod cambia a otro renderizador. También puedes elegir uno en la pestaña «Pantalla».
- **El mod no se instala.** Si el juego está en `Program Files`, abre el lanzador una vez como administrador.
- **Las partidas por LAN o IP no funcionan.** Activa DirectPlay en la pestaña «Correcciones».
- **Hay otro problema.** Activa el *diagnóstico* en la pestaña «Actualizaciones» y pulsa **Ctrl+Mayús+F12** cuando ocurra. Después adjunta la captura a un [issue de GitHub](../../issues).

Hay más en [Troubleshooting](docs/Troubleshooting.md) (en inglés).

**Atajos:** Alt+Intro cambia entre pantalla completa y ventana. La rueda del ratón o Ctrl+Más y Ctrl+Menos controlan el zoom, si está activado, y Ctrl+Retroceso vuelve al 100 %. Cualquier tecla salta un vídeo de introducción, y Esc los salta todos.

## Documentación

Estas páginas solo están en inglés.

| | |
|---|---|
| [Troubleshooting](docs/Troubleshooting.md) | Problemas frecuentes y cómo informar de un error |
| [Settings](docs/Settings.md) | Todas las opciones de `SWGBModern.ini` |
| [Comparison](docs/Comparison.md) | El mod comparado con cnc-ddraw, dgVoodoo2 y DDrawCompat |
| [Performance](docs/Performance.md) | Mediciones y cómo hacerlas |
| [Expanding Fronts](docs/ExpandingFronts.md) | Usar el mod con Expanding Fronts |
| [Linux](docs/Linux.md) | Preparación, con los comandos de cada distribución |
| [How the mod works](docs/HowItWorks.md) | Cada función y cómo está hecha |
| [How multiplayer works](docs/Multiplayer.md) | Órdenes más rápidas, mensajes perdidos, la misma cámara para todos y partidas desincronizadas |
| [How the original game works](docs/GameEngine.md) | Lo que descubrimos sobre el motor: pantallas, tiempos, multijugador y errores |
| [Rendering](docs/Rendering.md) | Cómo llega una imagen del juego a tu pantalla |
| [Color pipeline](docs/ColorPipeline.md) | Los formatos de imagen, las paletas y las funciones de dibujo del juego |
| [Building and testing](docs/Development.md) | Para desarrolladores |
| [Contributing](CONTRIBUTING.md) | Cómo ayudar en el proyecto |
| [Security policy](SECURITY.md) | Cómo informar en privado de un problema de seguridad |

## Licencia

MIT, consulta [LICENSE](LICENSE). SWGB Modern no está afiliado a Lucasfilm, LucasArts, Disney, Ensemble Studios ni GOG. No contiene archivos del juego.
