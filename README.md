<p align="center">
  <img src="docs/images/title.png" alt="Geometry Dash PSP" width="520">
</p>

<p align="center">
  A port of <b>Geometry Dash</b> to the <b>Sony PSP</b>, based on <a href="https://github.com/AleFunky/gd3ds">GD3DS</a> by AleFunky.<br>
  Un port de <b>Geometry Dash</b> para <b>Sony PSP</b>, basado en <a href="https://github.com/AleFunky/gd3ds">GD3DS</a> de AleFunky.
</p>

<p align="center">
  <a href="#english">English</a> · <a href="#español">Español</a>
</p>

<p align="center">
  <img src="docs/images/main_menu.png" alt="Main menu" width="400">
  <img src="docs/images/gameplay.png" alt="Gameplay" width="400">
  <img src="docs/images/gameplay_1.png" alt="Gameplay" width="400">
  <img src="docs/images/gameplay_2.png" alt="Gameplay" width="400">
  <img src="docs/images/gameplay_3.png" alt="Gameplay" width="400">
  <img src="docs/images/level_select.png?v=2" alt="Level select" width="400">
  <img src="docs/images/practice.png" alt="Practice mode" width="400">
  <img src="docs/images/icon_kit.png?v=2" alt="Icon kit" width="400">
</p>

> Geometry Dash and all of its assets belong to **RobTop Games**. This is a non-commercial fan project, not affiliated with or endorsed by RobTop Games. If you enjoy it, please support the original game.

---

## English

### About

Geometry Dash PSP brings AleFunky's Nintendo 3DS version of Geometry Dash ([GD3DS](https://github.com/AleFunky/gd3ds)) to the PSP. The game code is GD3DS's, almost untouched: the PSP side recreates the 3DS libraries it uses (libctru, citro2d, citro3d) on top of the PSP SDK, and the two 3DS screens were redesigned to fit on the PSP's single 480x272 screen.

### Features

- All the main levels, from Stereo Madness to **Fingerdash**, plus **Geometry Dash Meltdown** and **Geometry Dash World** in Extras
- **GD 2.1 support** (based on AleFunky's new [GD3DS](https://github.com/AleFunky/gd3ds) update): Spider, Robot, 2.1 orbs/pads, 2.1 triggers, deco objects, and GD 2.2-style gamemode portals
- **Online Levels**: search, filter (including Demon difficulties), download levels and custom Newgrounds songs directly on the PSP, view comments, and connect to Wi-Fi via the PSP system dialog
- New fixed physics, particles, player trails and level coins
- Practice mode, with auto-checkpoints on by default
- Custom levels (up to GD 2.1; GD 2.2 may work with issues) loaded from the Memory Stick
- Icon kit (up to Spider), settings, progress and statistics, all saved on the Memory Stick
- Every menu redesigned for one 480x272 screen, in 4 languages (English, Spanish, Italian, Portuguese)
- 30 FPS by default, with a **60 FPS Switch** option in the settings
- Music decoded on the PSP's Media Engine and streamed directly from the Memory Stick
- Runs on **every PSP model, including the PSP-1000 FAT**

Not included: the level editor, and GD 2.2+ objects and triggers.

### Installation

You need a PSP with custom firmware (for example 6.61 PRO-C, LME or ARK-4) and about 80 MB free on the Memory Stick.

1. Download the zip from [Releases](../../releases/latest).
2. Extract it and copy the `PSP` folder directly to the root of the Memory Stick. It contains `PSP\GAME\GeometryDashPSP\`, with `EBOOT.PBP`, `romfs` and `mstick` inside.
3. On the PSP, go to **Game > Memory Stick** and open **Geometry Dash PSP**.

The `mstick` folder next to the EBOOT keeps your progress, settings, saved online levels and custom levels. Delete that folder to start from scratch.

### Custom & online levels

- **Online levels**: go to **Creator** (the tools button) > **Search**. Press the **Server** button below the filters to connect your PSP to Wi-Fi. Downloaded levels are stored in `mstick\psp\gdpsp\saved_levels\`.
- **Manual custom levels**:
  1. Start the game once, so its folders get created.
  2. Get the level as a `.gmd` or `.gdlvl` file, for example with the [GDShare](https://geode-sdk.org/mods/hjfod.gdshare) mod or from [GDHistory](https://history.geometrydash.eu/).
  3. Copy it to `PSP\GAME\GeometryDashPSP\mstick\psp\gdpsp\external_levels\`.
  4. If it uses a custom song, copy the `.mp3` to `...\mstick\psp\gdpsp\saved_songs\`, named after its Newgrounds ID (for example `467339.mp3`).
  5. In the game: **Creator** (the tools button) > **Extras** button > **Custom**.

GD 2.1 levels are supported (Spider, Robot, 2.1 orbs/pads and triggers). Levels that use GD 2.2 features may work with issues, and very object-heavy levels may run slowly.

### Controls

| Button | Action |
|---|---|
| Cross | Jump / press the selected button |
| Circle | Back (on the main menu: quit the game) |
| Start | Pause |
| D-pad / analog stick | Move between buttons in the menus |

### Troubleshooting

The game writes `psp_log.txt` next to the EBOOT. If it crashes, copy that file **before** starting the game again (every start overwrites it) and open an [issue](../../issues) with it and with what you were doing at the time.

### Building

You need the [PSP toolchain](https://github.com/pspdev/pspdev) (`PSPDEV` set and its `bin` in `PATH`) and Python 3 with Pillow built with libimagequant support (Debian/Ubuntu's `python3-pil` is).

```
make -f Makefile.psp package                       # psp/out/gdpsp/: EBOOT.PBP + romfs/
make -f Makefile.psp deploy DEPLOY=/path/to/folder  # copy it to a folder (Memory Stick, etc.)
```

[README-PSP.md](README-PSP.md) explains how the port is organized. The original 3DS README is in [README-3DS.md](README-3DS.md).

### Credits

- **RobTop Games**: Geometry Dash and all of its assets.
- **AleFunky** and the GD3DS contributors: [GD3DS](https://github.com/AleFunky/gd3ds), the 3DS version this port is based on.
- **camila314**: the physics from Pathfinder, used by GD3DS.
- **rLeo**: PSP port.
- **Claude** (Anthropic): collaborator on the PSP port.
- **pspdev**: the PSP toolchain and SDK.

---

## Español

### Qué es

Geometry Dash PSP lleva a la PSP la versión de Geometry Dash para Nintendo 3DS hecha por AleFunky ([GD3DS](https://github.com/AleFunky/gd3ds)). El código del juego es el de GD3DS, casi sin cambios: del lado de la PSP se recrean las librerías de 3DS que usa (libctru, citro2d, citro3d) sobre el SDK de PSP, y las dos pantallas de la 3DS se rediseñaron para entrar en la única pantalla de 480x272 de la PSP.

### Características

- Todos los niveles principales, de Stereo Madness a **Fingerdash**, más **Geometry Dash Meltdown** y **Geometry Dash World** en Extras
- **Soporte de GD 2.1** (basado en la nueva actualización de [GD3DS](https://github.com/AleFunky/gd3ds) de AleFunky): Spider, Robot, orbes/pads 2.1, triggers 2.1, objetos de decoración y portales de gamemode estilo GD 2.2
- **Niveles online**: búsqueda, filtros (incluyendo dificultades Demon), descarga de niveles y canciones de Newgrounds directo en la PSP, comentarios y conexión Wi-Fi desde el menú del sistema de la PSP
- Nueva física corregida, partículas, estelas del jugador y monedas
- Modo práctica, con checkpoints automáticos activados por defecto
- Niveles custom (hasta GD 2.1; niveles de GD 2.2 pueden funcionar con fallos) cargados desde la Memory Stick
- Icon kit (hasta Spider), opciones, progreso y estadísticas, todo guardado en la Memory Stick
- Todos los menús rediseñados para una sola pantalla de 480x272, en 4 idiomas (inglés, español, italiano y portugués)
- 30 FPS por defecto, con la opción **60 FPS Switch** en los ajustes
- Música decodificada en el Media Engine de la PSP y reproducida en streaming directo desde la Memory Stick
- Funciona en **todos los modelos de PSP, incluida la PSP-1000 FAT**

No incluye: el editor de niveles, ni objetos y triggers de GD 2.2 en adelante.

### Instalación

Necesitás una PSP con custom firmware (por ejemplo 6.61 PRO-C, LME o ARK-4) y unos 80 MB libres en la Memory Stick.

1. Descargá el zip desde [Releases](../../releases/latest).
2. Descomprimilo y copiá la carpeta `PSP` directamente a la raíz de tu Memory Stick. Trae `PSP\GAME\GeometryDashPSP\`, con `EBOOT.PBP`, `romfs` y `mstick` adentro.
3. En la PSP, andá a **Juego > Memory Stick** y abrí **Geometry Dash PSP**.

La carpeta `mstick` al lado del EBOOT guarda el progreso, las opciones, los niveles online descargados y los niveles custom. Para empezar de cero, borrá esa carpeta.

### Niveles custom y online

- **Niveles online**: andá a **Creator** (el botón de herramientas) > **Search**. Apretá el botón **Server** abajo de los filtros para conectar tu PSP al Wi-Fi. Los niveles descargados se guardan en `mstick\psp\gdpsp\saved_levels\`.
- **Niveles custom manuales**:
  1. Abrí el juego una vez para que se creen sus carpetas.
  2. Conseguí el nivel como archivo `.gmd` o `.gdlvl`, por ejemplo con el mod [GDShare](https://geode-sdk.org/mods/hjfod.gdshare) o desde [GDHistory](https://history.geometrydash.eu/).
  3. Copialo a `PSP\GAME\GeometryDashPSP\mstick\psp\gdpsp\external_levels\`.
  4. Si usa una canción custom, copiá el `.mp3` a `...\mstick\psp\gdpsp\saved_songs\`, con el ID de Newgrounds como nombre (por ejemplo `467339.mp3`).
  5. En el juego: **Creator** (el botón de herramientas) > botón **Extras** > **Custom**.

Los niveles de GD 2.1 están soportados (Spider, Robot, orbes/pads y triggers de la 2.1). Los que usan cosas de GD 2.2 pueden funcionar con fallos, y los niveles con muchísimos objetos pueden ir lentos.

### Controles

| Botón | Acción |
|---|---|
| Cruz | Saltar / apretar el botón seleccionado |
| Círculo | Volver (en el menú principal: salir del juego) |
| Start | Pausa |
| Cruceta / stick | Moverse entre los botones de los menús |

### Si algo falla

El juego escribe `psp_log.txt` al lado del EBOOT. Si se cuelga, copiá ese archivo **antes** de volver a abrir el juego (cada arranque lo pisa) y abrí un [issue](../../issues) con el archivo y con lo que estabas haciendo en ese momento.

### Compilar

Necesitás el [toolchain de PSP](https://github.com/pspdev/pspdev) (`PSPDEV` configurado y su `bin` en el `PATH`) y Python 3 con Pillow compilado con soporte para libimagequant (el `python3-pil` de Debian/Ubuntu lo trae).

```
make -f Makefile.psp package                        # psp/out/gdpsp/: EBOOT.PBP + romfs/
make -f Makefile.psp deploy DEPLOY=/ruta/a/carpeta   # lo copia a una carpeta (Memory Stick, etc.)
```

[README-PSP.md](README-PSP.md) explica cómo está organizado el port. El README original de la versión de 3DS está en [README-3DS.md](README-3DS.md).

### Créditos

- **RobTop Games**: Geometry Dash y todos sus recursos.
- **AleFunky** y quienes colaboraron en GD3DS: [GD3DS](https://github.com/AleFunky/gd3ds), la versión de 3DS en la que se basa este port.
- **camila314**: la física de Pathfinder, que usa GD3DS.
- **rLeo**: port a PSP.
- **Claude** (Anthropic): colaborador en el port a PSP.
- **pspdev**: el toolchain y el SDK de PSP.
