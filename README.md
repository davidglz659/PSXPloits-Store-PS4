<div align="center">

<img src="assets/icon0.png" alt="PSXPloits Store logo" width="190">

# PSXPloits Store

**Native homebrew store for PlayStation 4**  
**Tienda nativa de aplicaciones homebrew para PlayStation 4**

![Platform](https://img.shields.io/badge/Platform-PS4-006FCD?style=flat-square)
![Languages](https://img.shields.io/badge/Languages-EN%20%7C%20ES%20%7C%20PT--BR-00BCD4?style=flat-square)
![License](https://img.shields.io/badge/License-GPL--2.0-22AA77?style=flat-square)
[![Downloads](https://img.shields.io/github/downloads/davidglz659/PSXPloits-Store-PS4/total?style=flat-square&label=Downloads&color=brightgreen)](https://github.com/davidglz659/PSXPloits-Store-PS4/releases)
## 🛠️ Tech Stack / Tecnologías utilizadas

![C++](https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![SDL2](https://img.shields.io/badge/SDL2-1572B6?style=for-the-badge)
![OpenOrbis](https://img.shields.io/badge/OpenOrbis-SDK-0088FF?style=for-the-badge)
![Python](https://img.shields.io/badge/Python-3776AB?style=for-the-badge&logo=python&logoColor=white)
![PHP](https://img.shields.io/badge/PHP-777BB4?style=for-the-badge&logo=php&logoColor=white)
![WordPress](https://img.shields.io/badge/WordPress-21759B?style=for-the-badge&logo=wordpress&logoColor=white)
![REST API](https://img.shields.io/badge/REST_API-009688?style=for-the-badge)
![JSON](https://img.shields.io/badge/JSON-000000?style=for-the-badge&logo=json&logoColor=white)
![Bash](https://img.shields.io/badge/Bash-4EAA25?style=for-the-badge&logo=gnubash&logoColor=white)
![GNU Make](https://img.shields.io/badge/GNU_Make-555555?style=for-the-badge)

[**Download latest release / Descargar última versión**](../../releases/latest) · [Official website / Web oficial](https://www.psxploits.com)

[English](#english) · [Español](#español)

</div>

---

## English

### About the project

**PSXPloits Store** is an independent, community-oriented homebrew store for PlayStation 4. Built as a native C++ application, it brings discovery, downloads and installation together in one console-friendly interface, without relying on an external web browser.

Our goal is to make it easier for the PS4 homebrew community to discover useful applications, find their latest available versions and access authorized releases from a single, curated catalog. The catalog is managed remotely, so new applications and information can be published without rebuilding the Store itself.

### Features

| Feature | Description |
| :--- | :--- |
| **Dynamic catalog** | Remotely managed catalog with app artwork, descriptions, categories and featured applications. |
| **Search and discovery** | Explore utilities, emulators, multimedia, ports, network tools and homebrew PKG stores. |
| **My apps** | Detect installed applications from the catalog and identify newer versions when supported by system metadata. |
| **Downloads and installation** | Download supported PKG files and request installation directly from the Store. |
| **Download queue** | Queue multiple applications and keep browsing the Store while a transfer runs. |
| **Pause and resume** | Keep partial downloads and resume supported HTTP Range transfers. Cancel downloads you no longer need. |
| **Persistent queue and history** | Recover pending downloads after reopening the Store and review recent activity, including verified downloads and confirmed installations. |
| **Download progress** | See progress, estimated transfer speed and remaining time. |
| **New and popular apps** | Discover newly published applications and browse a ranking based on reported verified downloads. |
| **App artwork cache** | Reuse locally cached cover images for quicker browsing. |
| **Store updates** | Check for new official Store versions and request their installation after confirmation. |
| **Multilingual interface** | English, Spanish and Brazilian Portuguese. |
| **Official community links** | Access the official website, YouTube and Telegram through QR codes. |
| **Package integrity** | HTTPS connections, package size checks, SHA-256 verification and Title ID checks before installation. |

### Requirements

- A PlayStation 4 with a compatible homebrew environment (for example, a compatible GoldHEN setup).
- An internet connection for the online catalog, artwork and downloads.
- Enough free storage space for the package and its installation.
- A compatible system package installer for the initial Store installation.

PSXPloits Store is a homebrew application, not a jailbreak or firmware updater. Compatibility can vary depending on the console, firmware, homebrew environment and package. No universal firmware compatibility is claimed.

### Installation

1. Open the [**Releases**](../../releases) page.
2. Select the latest official release and download the `.pkg` file from **Assets**.
3. Transfer the PKG to your PS4 using your usual supported method.
4. Install it using your compatible package installer.
5. Launch **PSXPloits Store** from the PS4 home screen. The catalog will refresh automatically when an internet connection is available.

Future Store updates can be detected from within the application. Review and confirm the update, then close the Store when requested so the system can process the installation.

### Controls

| Controller input | Action |
| :--- | :--- |
| D-pad | Navigate the interface |
| L1 / R1 | Switch between sections |
| X / Cross | Select, confirm, pause or resume a download in Downloads |
| Square | Search or cancel a selected download |
| Triangle | Refresh the catalog; open History from Downloads |
| Circle | Go back or exit when idle |

### Downloads and privacy

Downloads run in the background **while the Store is open**. If the application is closed or suspended, transfers are not guaranteed to continue; the persistent queue and partial files allow supported downloads to resume on reopening. Servers without HTTP Range support may require the transfer to restart.

The Store can report anonymous verified download and confirmed installation events to the official PSXPloits server for aggregate statistics. These events do not include a persistent console identifier or an account name. Anonymous statistics can be disabled in Settings. Reported counts are approximate, not unique user counts.

### Support and feedback

- 🌐 [Official website](https://www.psxploits.com)
- ▶️ [YouTube — DavidGLZ](https://www.youtube.com/@davidglz625)
- ✈️ [Telegram — @daviidglz](https://t.me/daviidglz)

If you report an issue, please include your Store version, PS4 firmware version, homebrew environment, exact error message and the steps needed to reproduce it. Do not share personal information, console serial numbers or private credentials.

### Roadmap

The project is under active development. Future improvements will focus on performance, accessibility, catalog management, download reliability and the overall discovery experience. Planned features are not guarantees of availability in any particular release.

---

## Español

### Sobre el proyecto

**PSXPloits Store** es una tienda independiente de aplicaciones homebrew para PlayStation 4, orientada a la comunidad. Está desarrollada de forma nativa en C++ y reúne la búsqueda, descarga e instalación de aplicaciones en una interfaz adaptada al mando de la consola, sin depender de un navegador externo.

Nuestro objetivo es facilitar que la comunidad de PS4 descubra aplicaciones útiles, encuentre sus últimas versiones disponibles y acceda a distribuciones autorizadas desde un único catálogo. El catálogo se administra de forma remota, por lo que podemos añadir nuevas aplicaciones y actualizar sus datos sin recompilar la Store.

### Funcionalidades

| Funcionalidad | Descripción |
| :--- | :--- |
| **Catálogo dinámico** | Catálogo administrado remotamente, con carátulas, descripciones, categorías y aplicaciones destacadas. |
| **Buscador y categorías** | Explora herramientas, emuladores, multimedia, ports, aplicaciones de red y tiendas de PKGs homebrew. |
| **Mis aplicaciones** | Detecta las aplicaciones instaladas que forman parte del catálogo e identifica nuevas versiones cuando los metadatos del sistema lo permiten. |
| **Descarga e instalación** | Descarga archivos PKG compatibles y solicita su instalación directamente desde la Store. |
| **Cola de descargas** | Añade varias aplicaciones a la cola y sigue navegando mientras otra se descarga. |
| **Pausar y reanudar** | Conserva las descargas parciales y continúa las transferencias cuando el servidor admite HTTP Range. También permite cancelarlas. |
| **Cola persistente e historial** | Recupera las descargas pendientes al volver a abrir la Store y consulta las operaciones recientes, incluidas las descargas verificadas e instalaciones confirmadas. |
| **Progreso de descarga** | Visualiza el progreso, la velocidad estimada y el tiempo restante. |
| **Novedades y populares** | Descubre aplicaciones nuevas y consulta el ranking basado en las descargas verificadas comunicadas por la Store. |
| **Caché de carátulas** | Reutiliza imágenes guardadas localmente para agilizar la navegación. |
| **Actualizaciones de la Store** | Comprueba si hay nuevas versiones oficiales de la aplicación y solicita su instalación tras confirmar. |
| **Interfaz multilingüe** | Español, inglés y portugués brasileño. |
| **Enlaces oficiales** | Acceso a la web, YouTube y Telegram mediante códigos QR. |
| **Verificación de paquetes** | Conexiones HTTPS, comprobación del tamaño, SHA-256 y Title ID antes de instalar. |

### Requisitos

- Una PS4 con un entorno homebrew compatible, por ejemplo, una configuración compatible de GoldHEN.
- Conexión a Internet para el catálogo online, las carátulas y las descargas.
- Espacio de almacenamiento suficiente para el paquete y su instalación.
- Un instalador de paquetes del sistema compatible para la instalación inicial de la Store.

PSXPloits Store es una aplicación homebrew, no un método para liberar la consola ni un actualizador de firmware. La compatibilidad puede variar según la consola, el firmware, el entorno homebrew y el paquete. No se garantiza compatibilidad universal.

### Instalación

1. Entra en [**Releases**](../../releases).
2. Selecciona la última versión oficial y descarga el archivo `.pkg` del apartado **Assets**.
3. Transfiere el PKG a tu PS4 mediante tu método compatible habitual.
4. Instálalo con el instalador de paquetes de tu consola.
5. Abre **PSXPloits Store** desde el menú principal de PS4. El catálogo se actualizará automáticamente cuando haya conexión.

La aplicación puede detectar futuras versiones de la propia Store. Revisa y confirma la actualización y, cuando se solicite, cierra la aplicación para que el sistema pueda procesar la instalación.

### Controles

| Botón | Función |
| :--- | :--- |
| Cruceta | Navegar por la interfaz |
| L1 / R1 | Cambiar de apartado |
| X | Seleccionar, confirmar, pausar o reanudar en Descargas |
| Cuadrado | Buscar o cancelar la descarga seleccionada |
| Triángulo | Actualizar el catálogo; abrir el historial desde Descargas |
| Círculo | Volver o salir cuando no hay una operación activa |

### Descargas y privacidad

Las descargas funcionan en segundo plano **mientras la Store está abierta**. Si la aplicación se cierra o suspende, no se garantiza que sigan ejecutándose; la cola persistente y los archivos parciales permiten recuperar las transferencias compatibles al volver a abrirla. Los servidores sin soporte HTTP Range pueden requerir reiniciar la descarga.

La Store puede enviar eventos anónimos de descargas verificadas e instalaciones confirmadas al servidor oficial de PSXPloits para elaborar estadísticas agregadas. Estos eventos no incluyen un identificador permanente de consola ni un nombre de cuenta. Las estadísticas anónimas pueden desactivarse desde Ajustes. Los recuentos son aproximados y no equivalen a usuarios únicos.

### Soporte y comunidad

- 🌐 [Web oficial](https://www.psxploits.com)
- ▶️ [YouTube — DavidGLZ](https://www.youtube.com/@davidglz625)
- ✈️ [Telegram — @daviidglz](https://t.me/daviidglz)

Para informar de un problema, indica la versión de la Store, versión del firmware de PS4, entorno homebrew, mensaje de error exacto y pasos para reproducirlo. No compartas información personal, números de serie de consola ni credenciales privadas.

### Desarrollo futuro

El proyecto está en desarrollo activo. Las futuras mejoras se centrarán en el rendimiento, la accesibilidad, la gestión del catálogo, la fiabilidad de las descargas y la experiencia para descubrir aplicaciones. Las funciones planificadas no implican una fecha de publicación ni un compromiso de disponibilidad en una versión concreta.

---

## Credits / Créditos

- **PSXPloits / DavidGLZ** — project direction, branding and independent catalog / dirección del proyecto, identidad visual y catálogo independiente.
- **FPKGi Native 1.03 contributors** — GPL-2.0 upstream project on which the native client is based / proyecto original GPL-2.0 en el que se basa el cliente nativo.
- **OrbisShelf contributors** — portions of the native code, MIT license / partes del código nativo, licencia MIT.
- **OpenOrbis PS4 Toolchain and LibOrbisPkg** — toolchain and packaging tools / herramientas de compilación y empaquetado.
- **Project Nayuki, stb_image, Mozilla NSS and DejaVu** — included libraries and assets under their respective licenses / bibliotecas y recursos incluidos según sus respectivas licencias.

See [NOTICE](NOTICE), [LICENSE](LICENSE) and [LICENSES](LICENSES/) for the preserved attribution and license information.  
Consulta [NOTICE](NOTICE), [LICENSE](LICENSE) y [LICENSES](LICENSES/) para los avisos y licencias correspondientes.

## License / Licencia

The PSXPloits Store client is distributed under the **GNU General Public License, version 2 (GPL-2.0)**. Corresponding source code and build scripts are available with official releases. Third-party components retain their own licenses. The distribution of the client does not grant rights to any third-party application or content.

El cliente de PSXPloits Store se distribuye bajo la **GNU General Public License, versión 2 (GPL-2.0)**. El código fuente correspondiente y los scripts de compilación se ofrecen junto a las versiones oficiales. Los componentes de terceros conservan sus propias licencias. La distribución del cliente no concede derechos sobre aplicaciones o contenido de terceros.

## Disclaimer / Aviso

PSXPloits Store is an independent community project and is not affiliated with, endorsed by or an official service of Sony Interactive Entertainment. PlayStation and PS4 are trademarks of their respective owners. Use the Store only to access and distribute software you are authorized to use and share.

PSXPloits Store es un proyecto independiente de la comunidad, sin afiliación, patrocinio ni carácter de servicio oficial de Sony Interactive Entertainment. PlayStation y PS4 son marcas de sus respectivos propietarios. Utiliza la Store únicamente para acceder y distribuir software cuyo uso y distribución estén autorizados.

---

<div align="center">

**Made for the PS4 homebrew community · Creado para la comunidad homebrew de PS4**

[PSXPloits.com](https://www.psxploits.com)

</div>
