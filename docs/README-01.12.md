# PSXPloits Store · v01.12

Cliente **nativo C++/SDL2 para PS4 homebrew**. No requiere WebKit, navegador, ni reconstruir Mesa. Derivado de FPKGi Native 1.03, GPLv2, con nueva interfaz, administración de catálogo y marca propias. La instalación nativa en consola requiere un entorno homebrew compatible; usa BGFT/AppInstUtil, heredados de la base. No se distribuye ningún juego comercial ni PKG de terceros.

## Versión 01.12 · Instalación automática desde la Store

Esta versión prueba una ruta alternativa para una primera instalación cuando la carga del módulo AppInstUtil falla con `0x80020008`. Es el caso comunicado con BTAudio4 en PS4 14.02. La disponibilidad de BGFT en esa consola está pendiente de comprobar.

- El flujo habitual con AppInstUtil se conserva cuando está disponible. Si falla la carga del módulo con ese código, la Store intenta usar BGFT por separado para una app nueva. No fuerza actualizaciones ni modifica permisos del sistema. Esta alternativa no se aplica a la propia Store ni a una app que ya se ha detectado instalada.
- Antes de enviar el archivo se verifica su tamaño, cabecera, identificador y SHA-256 cuando consta en la ficha. Se comprueban los metadatos locales disponibles. Si se detecta una instalación existente o un error de acceso a sus metadatos, la ruta alternativa se detiene.
- BGFT debe aceptar el registro y el inicio de la tarea. La Store espera que BGFT indique el fin de la copia y comprueba repetidamente el identificador y la versión en los metadatos de la consola. Si no puede confirmar la instalación, se mantiene el archivo y no se contabiliza como instalada.
- Si BGFT tampoco está disponible, se muestra el error y se conserva el PKG. La Store no requiere que el usuario seleccione un archivo en el instalador externo.
- Las pruebas de escritorio simulan los servicios de la consola y los metadatos. Usan un archivo sintético, sin incluir ni instalar el paquete real de BTAudio4. No se ha probado la versión en una consola.

### Prueba de la 01.12

1. Compila en una carpeta nueva e instala la actualización sobre la Store anterior. No borres los datos de PSXPloits Store.
2. En Descargas pulsa X una vez sobre BTAudio4 si su intento anterior está detenido. Si no aparece en la cola, selecciona la misma versión en su ficha y añádela de nuevo. La Store verifica y reutiliza el PKG si lo encuentra en la ruta anterior.
3. Mantén la Store abierta mientras termina. Si aparece «Enviada a PS4 · sin confirmar», revisa si la app aparece en el menú de PS4 antes de repetir la operación.
4. Si falla, guarda el texto exacto y el archivo `/data/PSXPloits-Store-boot.log`. Las marcas `APP_MODULE_UNAVAILABLE_TRY_BGFT`, `BGFT_ONLY_BEGIN`, `BGFT_ONLY_FAILED`, `INSTALL_SUBMITTED` e `INSTALL_CONFIRMED` distinguen la selección de la ruta, el inicio, el fallo, el envío y la confirmación. Si vuelves a abrir la Store una vez, el registro anterior lleva el sufijo `.previous`.

## Versión 01.11 · Carga de AppInstUtil y BGFT

En la 01.10, el mensaje `INSTALL CHECK UNAVAILABLE - PKG KEPT: libSceAppInstUtil.sprx failed (0x80020008)` aparece al intentar cargar el módulo de instalación por ruta. En ese punto el PKG ya ha pasado las comprobaciones del cliente y se conserva en `/data/PSXPloitsStore/downloads/`. No se había enviado esa instalación a BGFT.

La 01.11 busca primero los servicios en los módulos que ya están cargados en el proceso. Si falta uno, solicita al gestor de módulos de PS4 el identificador de AppInstUtil o BGFT que define OpenOrbis. Después comprueba que las funciones necesarias estén disponibles. Desaparece la carga manual de los archivos SPRX por ruta.

### Cómo probar la 01.11

1. Compila en una carpeta nueva con los comandos del apartado 1 e instala la actualización sobre la Store anterior. Conserva los archivos de datos de la consola y la ficha de WordPress.
2. En Descargas pulsa X una vez sobre la app fallida. Si ya no figura en la cola, abre su misma versión en el catálogo y añádela de nuevo. Si encuentra el archivo con el mismo nombre, lo vuelve a verificar antes de iniciar la instalación.
3. Si vuelve a fallar, guarda el texto exacto y el archivo `/data/PSXPloits-Store-boot.log`. Si ya has abierto la Store una vez más, usa el registro que termina en `.log.previous`. Las marcas `SERVICE_RESIDENT` y `SYSMODULE_READY` identifican la vía de carga utilizada. `APP_BIND_FAILED` o `BGFT_BIND_FAILED` indican el servicio que no estaba disponible.

Las pruebas de instalación en Linux usan funciones simuladas. El funcionamiento de estos servicios en el firmware de la consola requiere una prueba en PS4. La interfaz, el logo y la configuración WordPress permanecen iguales.

## Versión 01.10 · Recuperación tras el cierre de la 01.09

El registro recibido de la 01.09 termina en `WORKER_START - package`. No contiene una traza de excepción que permita atribuir el cierre a una función concreta. Esta compilación corrige el orden de carga y comprueba los servicios antes de usarlos. Queda pendiente su validación en consola.

- AppInstUtil y BGFT se cargan y se comprueba la disponibilidad de sus funciones antes de inicializarlos. Si no están disponibles se registra el error. El PKG verificado se conserva en `/data/PSXPloitsStore/downloads/` cuando no se puede iniciar la instalación.
- Se comprueban tamaño, cabecera, SHA-256 cuando se proporciona y correspondencia del identificador del paquete antes de invocar el instalador. Se comprueba de nuevo el título con el servicio nativo.
- Descargas distingue las fases de verificación, comprobación de la instalación anterior, inicio e instalación. Una entrada recuperada que ya tiene un archivo completo espera una pulsación de X para evitar reintentos automáticos tras un cierre.
- El registro guarda los pasos de la transferencia, la verificación y los servicios. Al iniciar se conserva la sesión anterior con el sufijo `.previous`.
- El catálogo, los recursos de marca, los controles y el buscador siguen siendo los de la versión anterior. No hace falta reinstalar el plugin de WordPress.

### Prueba en PS4

1. Compila en una carpeta nueva como se indica en el apartado 1. Instala la actualización y revisa si la app que estabas descargando ya aparece instalada o se está instalando en el sistema.
2. Si sigue pendiente, abre Descargas. Selecciona la entrada recuperada y pulsa X una vez. Si no aparece, abre la misma versión en su ficha y añádela de nuevo. Conserva los archivos de la descarga previa.
3. Ante un nuevo cierre, copia `/data/PSXPloits-Store-boot.log` antes de abrir la tienda. Si ya la has abierto una vez, copia `/data/PSXPloits-Store-boot.log.previous`. También se intenta escribir en la raíz de un USB conectado. Indica el nombre y la versión de la app junto al registro.
4. Si aparece un error de instalación sin cierre, conserva el código, el nombre del módulo o función y el PKG. Las pruebas de módulos ausentes y llamadas al instalador utilizan servicios simulados en Linux.

## Cambios de la versión 01.09

- El mando usa una sola lectura por ciclo. La cruceta tiene prioridad. Tras abrir la Store deja el stick izquierdo centrado un instante. Una inclinación moderada mueve una posición y una inclinación fuerte mantenida repite. L1/R1 cambian de pestaña y L2/R2 de página en listas y cuadrículas.
- Buscar tiene su propia lista de resultados por nombre o desarrollador. Cuadrado o derecha al final de una fila pasa a la lista. X abre la ficha. Círculo vuelve a la lista, después al teclado y finalmente a Inicio. La búsqueda ya no filtra Inicio.
- X en una ficha añade la app y abre Descargas. Las tareas nuevas arrancan automáticamente al quedar libre el trabajador. Si ya hay una entrada para esa app, se abre su fila y se reanuda si estaba detenida. Se evita que mantener X pause la descarga recién añadida.
- El guardado de la cola se hace en segundo plano. Los fallos nuevos se muestran como Error, separados de las pausas manuales. Las entradas antiguas marcadas en pausa siguen necesitando una pulsación de X para reintentar.
- Se mide la longitud lógica del archivo abierto para verificar y reanudar. Si el parcial está completo se comprueba sin solicitarlo otra vez. Se mantienen los controles de tamaño, formato, SHA-256 cuando figura en la ficha e identidad del paquete. Un archivo realmente truncado o corrupto sigue rechazándose.
- Al recibir una carátula se conservan las texturas que no han cambiado. Se mantienen el logo, el ID, la conexión WordPress y el plugin 1.4.0.

### Verificación de la 01.09

`make host-tests` incluye pruebas de las pulsaciones, filtros, selección, persistencia y simulaciones locales de HTTP 200 y 206 con metadatos de tamaño incorrectos. Las cabeceras de `tests/mock` solo se usan en las pruebas de descarga e instalación. No se incluyen en el PKG. Las pruebas de escritorio no validan los servicios de PS4.

Primera prueba en consola recomendada antes de publicar la actualización

1. Abre Buscar, escribe dos letras, pasa a Resultados, abre una ficha y vuelve con Círculo. Comprueba que Inicio muestra el catálogo habitual.
2. Prueba pulsaciones cortas y mantenidas de la cruceta y el stick. Prueba L1/R1 entre pestañas y L2/R2 en una lista de más de una página.
3. En Descargas pulsa X una vez sobre el intento anterior. Si el archivo estaba completo debería pasar a verificación. Si falla de nuevo, apunta el nombre, versión y mensaje entero antes de cancelar o borrar archivos.
4. En una app nueva autorizada, pulsa X una vez y suelta. Comprueba que aparece en Descargas y arranca al quedar libre la cola. Prueba la pausa y la reanudación, espera la confirmación de instalación del sistema y revisa Mis apps.

## 1. Compilar la Store conectada a PSXPloits

Descomprime el ZIP en el home de Ubuntu/WSL. En la terminal:
```bash
cd ~/PSXPloits-Store-v01.12
export OO_PS4_TOOLCHAIN="$HOME/proyectos/psbox-cloud-gaming-v1.8.0/ps4-toolchain"
bash compilar.sh
```

El script inspecciona el SDK antes de compilar. Se requiere **OpenOrbis completo**, preferentemente v0.5.4 LLVM18 (el SDK usado por la base), además de clang/clang++, ld.lld, make, Python 3 y bibliotecas SDL2 de PS4. El directorio Pacbrew puede no tener el formato de SDK de OpenOrbis completo; si el SDK guardado anteriormente no es suficiente, usa el oficial en:
https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4

No necesitas volver a ejecutar build-webkit.sh. El archivo, si se compila correctamente, será `out/PSXPloits-Store-v01.12.pkg`. Para abrir la carpeta desde WSL:
```bash
explorer.exe "$(wslpath -w "$PWD/out")"
```
El título visible en PS4 es PSXPloits Store, ID PSXP00001, icono de bolsa con el logotipo azul y plateado PSX y el nombre PSXPLOITS STORE (assets/icon0.png). Para evitar problemas de ICU y OpenSSL de antiguos PkgTool, compilar.sh prefiere el empaquetador de PS4-Kit/Pacbrew si está instalado. Se puede fijar manualmente con PKGTOOL. Con el endpoint ya configurado, el catálogo se obtiene de WordPress; si aún no has publicado apps, mostrará una lista vacía. El modo de demostración no contiene enlaces de descarga. En la consola, comprueba primero los controles, estabilidad, idiomas y salida. Las versiones 01.00 y 01.01 fueron probadas por el usuario en PS4. La interfaz 01.06 ha sido renderizada en escritorio a 1920×1080; la compilación, ejecución e instalación en una PS4 real aún requieren validación.

## 2. Activar tu catálogo dinámico

La versión 1.4.0 del plugin de WordPress, ya entregada con las carátulas automáticas, es compatible con esta revisión. Si ya está instalada y funciona, no hace falta volver a instalarla. Para instalaciones nuevas, comprime la carpeta `wordpress/psxploits-store` respetando su nombre y súbela desde Plugins → Añadir nuevo → Subir plugin. Actívalo. Abre **PSXPloits Store** en el menú de administración. Introduce los enlaces reales de YouTube y Telegram. La web oficial viene configurada como `https://www.psxploits.com` y puedes editarla aquí. Añade homebrews cuya redistribución esté autorizada. El plugin proporciona una URL pública del estilo `https://TU-DOMINIO/wp-json/psxploits-store/v1/catalog`. Usa la URL exacta mostrada.

En el proyecto WSL:
```bash
bash configurar.sh 'https://TU-DOMINIO/wp-json/psxploits-store/v1/catalog'
bash compilar.sh
```
(Esta revisión ya incluye de forma predeterminada https://psxploits.com/wp-json/psxploits-store/v1/catalog; solo cambia el endpoint si lo necesitas.) La app intenta actualizar el catálogo al abrir y con Triángulo. Tras configurar el endpoint, las altas/ediciones/cambios de redes no requieren reconstruir el PKG. La URL de PSXPloits también está incorporada en el ejecutable como respaldo; si no se puede leer el archivo de configuración, se usará esa URL. Los errores de lectura y la URL seleccionada se anotan en el registro de arranque. También puede configurarse el endpoint en consola mediante el archivo local `/data/PSXPloitsStore/store-url.txt`, una única URL HTTPS.

Cada entrada requiere nombre, Title ID, versión, URL directa HTTPS, tamaño exacto en bytes y SHA-256. Usa solo archivos que puedes distribuir. Desde WSL:
```bash
stat -c %s archivo.pkg
sha256sum archivo.pkg
```
El cliente verifica tamaño, magic y SHA-256 y luego usa BGFT/AppInstUtil para instalar. No se instala nada al abrir la ficha; pulsa X en Añadir a descargas para iniciar el trabajo y pasar a Descargas. La actualización de la propia Store conserva una confirmación específica. Solo se borra el PKG local tras verificar la finalización según el sistema heredado; archivos fallidos se conservan. No alojes archivos PKG en WordPress si tu hosting no permite su tamaño: el catálogo puede usar URLs HTTPS autorizadas en otro servidor.

## 3. Novedades de la versión 01.01

- **Mis apps**: muestra las aplicaciones del catálogo cuyo Title ID detecta AppInstUtil como instalado. Lee APP_VER y TITLE_ID de param.sfo local cuando está disponible. Si no puede conocer la versión, no ofrece una sobreescritura. Compara versiones numéricas separadas por puntos (01.10 > 01.09); no adivina equivalencias entre nombres de versiones y APP_VER. No lista aplicaciones ajenas al catálogo.
- **Actualizaciones**: si el catálogo publica una versión superior con el mismo Title ID, aparece Actualizar. Se verifican tamaño, SHA-256 y Title ID del PKG antes de pedir a BGFT que lo instale. No se desinstala nada automáticamente. Algunos PKG completos o combinaciones de firmas pueden ser rechazados por el sistema; se conserva el archivo descargado para revisión.
- **Descargas**: cola de hasta 32 pendientes, una transferencia/instalación a la vez. Puedes añadir más desde sus fichas mientras se descarga otra. Cuadrado cancela sólo una descarga HTTP en curso (puede esperar hasta el timeout de red) o retira un elemento en espera. No cancela una instalación ya sometida a BGFT. Desde 01.02 la cola, estados de pausa e historial se conservan en disco. Las descargas canceladas eliminan el parcial; las fallidas conservan el archivo para diagnóstico. Se muestra velocidad estimada y tiempo restante de transferencia.
- **Actualización de la Store**: el plugin añade un formulario “Actualizaciones de PSXPloits Store”. Publica únicamente un PKG oficial del mismo Title ID/Content ID con versión XX.YY superior. El cliente nuevo consulta el catálogo oficial al abrir y presenta una confirmación si hay una versión posterior; el usuario acepta la descarga y se verifica el PKG. Al aceptar BGFT el trabajo se pide cerrar la Store y comprobar el estado de la instalación en el menú de PS4. No afirma que haya finalizado, no elimina el PKG local y no fuerza desinstalación si BGFT lo rechaza. Si falla, se puede recuperar el PKG verificado de /data/PSXPloitsStore/downloads y probar la instalación manual autorizada. El cliente 01.00 requiere una última instalación manual de 01.01.
- Para publicar una futura versión: modifica VERSION en Makefile (el mismo valor se usa en SFO y el ejecutable), ejecuta make clean y bash compilar.sh, prueba el PKG en una consola, súbelo a un alojamiento HTTPS autorizado e introduce versión, enlace directo, tamaño y SHA-256 en el plugin. No publiques una versión no probada. Mantén el Title ID PSXP00001 y Content ID IV0000-PSXP00001_00-PSXPLOITSSTORE01. El aviso de autoactualización sólo acepta el endpoint oficial de psxploits.com (con o sin www).

## 4. Novedades 01.02

- **Segundo plano dentro de la Store**: el worker continúa descargando mientras navegas, buscas y exploras otras fichas. Cola e historial persisten en `/data/PSXPloitsStore/activity.dat`. Si cierras completamente la aplicación o se suspende, no se garantiza que el worker siga ejecutándose. Al volver, recupera los trabajos pendientes (excepto la actualización de la propia Store, que requiere confirmación reciente). No se instala ningún servicio privilegiado ni se desactiva la verificación de los PKGs.
- **Pausar/reanudar**: en Descargas pulsa X sobre la transferencia activa para pausarla, o X sobre una entrada en espera para alternar pausa/reanudación. Cuadrado cancela y elimina su archivo parcial. Una descarga fallida por red queda disponible para reintentarla. El cliente solicita HTTP Range y sólo añade bytes si recibe un Content-Range coherente; si el servidor responde 200 ignorando Range, reinicia de forma segura la transferencia. Los parciales de 01.02 se ligan al SHA-256 completo y se vuelven a verificar íntegramente antes de instalar. No se retoma un parcial antiguo de 01.01. No se pausa ni cancela una instalación ya sometida a BGFT.
- **Historial**: Triángulo desde Descargas abre las últimas 100 operaciones de descargas verificadas, instalaciones confirmadas, pausas, cancelaciones y errores. Círculo vuelve a Descargas. Las fechas proceden del reloj de la consola y se muestran en UTC.
- **Novedades**: detecta Title IDs nuevos comparando el catálogo anterior con el actual al iniciar o pulsar Triángulo. Marca el apartado Novedades hasta visitarlo; no genera avisos masivos en el primer catálogo sin referencia anterior. Mantiene hasta 128 novedades recientes.
- **Populares**: ranking de descargas verificadas por Title ID, a partir de `GET /wp-json/psxploits-store/v1/stats`. Se actualiza al consultar el catálogo y queda disponible en caché. Si todavía no hay estadísticas, el apartado está vacío.
- **Estadísticas en WordPress**: el plugin 1.4.0 conserva la funcionalidad de estadísticas incorporada en 1.2.0. Crea dos tablas nuevas para contadores acumulados y deduplicación, con migración al activar/entrar en administración. El panel PSXPloits Store muestra descargas e instalaciones agregadas por aplicación. El cliente comunica eventos anónimos únicamente al dominio oficial sobre HTTPS por POST `/wp-json/psxploits-store/v1/events`, después de verificar la descarga o confirmar la instalación. No envía cuenta, nombre, serie de consola ni identificador permanente; cada evento tiene un ID aleatorio de un solo uso. En Ajustes se pueden desactivar los eventos y borrar el envío pendiente. El servidor aplica una limitación aproximada de 120 solicitudes por IP/hora mediante hash temporal, valida ID/versión/SHA del catálogo y conserva IDs de eventos durante 30 días para evitar duplicados; conserva los contadores agregados. Son estadísticas aproximadas (no usuarios únicos, no auditoría de seguridad, pueden faltar eventos offline o de versiones antiguas y los clientes públicos pueden enviar eventos falsos). El alojamiento o CDN puede tener sus propios registros.
- **Prueba recomendada**: instala el plugin y visita `https://psxploits.com/wp-json/psxploits-store/v1/stats` (debe devolver un objeto DOWNLOADS vacío o con contadores). Compila 01.12, descarga un homebrew autorizado, pausa y reanuda, y observa el historial y el contador en WordPress. Publica una nueva app desde WordPress y actualiza con Triángulo para probar Novedades. Prueba la actualización de la Store sólo después de verificar el PKG en una consola.

## 5. Novedades 01.04 y correcciones 01.05

- Se conservan las carátulas de 01.04: hasta 128 imágenes PNG/JPEG, hasta 4 MiB por portada y 256 MiB agregados. Se mantiene la caché y el catálogo dinámico de WordPress.
- En las fichas normales, una pulsación de X añade el homebrew a la cola y abre directamente Descargas. La autoactualización de la Store conserva su confirmación.
- Las descargas de PKG tienen prioridad sobre la carga de portadas. Si una consulta nativa de instalación falla, se puede descargar y verificar el archivo; no se instala a ciegas si no se puede comprobar el estado del título.
- Se corrige la inicialización de AppInstUtil/BGFT y se pasa el Content ID del archivo verificado junto con la ruta visible por el servicio de instalación.
- Los errores previos al envío a BGFT dejan la entrada en pausa para reintentar con X. Si el servicio de instalación falla, el PKG verificado se conserva en `/data/PSXPloitsStore/downloads`. La última operación muestra el motivo y el registro de arranque recoge el error técnico.
- No se cambia el TITLE_ID, el CONTENT_ID ni el endpoint del catálogo. No hay que rehacer ni importar las fichas en WordPress.

## 6. Novedades 01.06: identidad visual PSXPloits

- Interfaz nativa SDL2 renovada en azul noche, azul eléctrico, cian y plateado. El logo original de PSX (assets/brand.png) se incluye en el PKG y se carga junto a la fuente sin conexión. El icono externo conserva la bolsa oficial.
- Se mantienen ocho tarjetas por página, las carátulas de WordPress, las categorías y todos los controles. Las tarjetas distinguen visualmente selección, categoría, novedades destacadas, estado de instalación y cola.
- Se han renovado el buscador, categorías con iconos y recuentos, fichas, panel de redes con QR, ajustes, historial y las filas de descargas con porcentajes y barra de progreso.
- Las tres traducciones se conservan. Se muestran símbolos de mando nativos y el estado de la transferencia, incluida la velocidad y el error real.
- Las correcciones de descarga/instalación 01.05 permanecen intactas. La URL del catálogo, el TITLE_ID y el CONTENT_ID no cambian. No es necesario reinstalar el plugin WordPress 1.4.0 ni volver a importar las fichas.

## Controles
- Cruceta y stick izquierdo para moverse por tarjetas, categorías, teclado y resultados.
- L2/R2 para ir a la página anterior o siguiente.
- L1/R1: Inicio, Categorías, Buscar, Novedades, Populares, Mis apps, Descargas y Ajustes.
- X: entrar, elegir, añadir a descargas; confirmar la actualización de la propia Store.
- Cuadrado: búsqueda rápida / alternar teclado y resultados; en Descargas cancela la transferencia activa o quita el elemento seleccionado de la cola. X pausa/reanuda; Triángulo abre el historial.
- Triángulo: refrescar desde Inicio, Novedades, Populares o Mis apps / borrar carácter en Buscar / historial en Descargas.
- Círculo: regresar / salir desde Inicio estando inactivo.
- Categorías: Todas, Herramientas, Emuladores, Multimedia, Ports, Internet y red, Tiendas de PKGs (solo aplicaciones homebrew autorizadas).
- Idioma: Español, English, Português (Brasil). Detecta la preferencia del sistema mediante SystemService y guarda selección manual; inglés de respaldo. Las descripciones se leen del catálogo y usan inglés si falta la traducción.

## 7. Correcciones de v01.07

- Se conserva el diseño visual de v01.06, los dos idiomas adicionales, la identidad PSXPloits, el mismo título/Title ID y el plugin WordPress 1.4.0.
- El arranque dibuja la primera pantalla y actualiza el catálogo sin ejecutar AppInstUtil previamente. La detección automática de apps y versiones utiliza los archivos PARAM.SFO de las aplicaciones que sean accesibles. En **Mis apps**, Triángulo solicita también una comprobación nativa explícita; si la metadata no es accesible el estado puede seguir siendo desconocido. Las verificaciones nativas de instalación de PKG se mantienen.
- Las carátulas visibles (hasta ocho) se descargan individualmente en segundo plano. Los paquetes en cola tienen prioridad sobre la siguiente petición de carátula. El decodificador PNG/JPEG usa una ruta sin SIMD, limita los originales a 4 MiB y 2048 px por lado y reduce el resultado a un máximo de 640 px por lado. Solo se crean texturas SDL en el hilo de la interfaz. La caché de RAM se limita a la vista actual y la caché en disco utiliza 128 posiciones por URL verificadas. Si una imagen falla, se conserva la vista de reserva y la app sigue funcionando. La barra inferior indica cuántas carátulas aparecen, URLs ausentes y el primer error de descarga/decodificación.
- Las peticiones de imágenes prefieren JPEG/PNG y solicitan datos sin compresión HTTP adicional. Triángulo actualiza el catálogo y vuelve a solicitar las carátulas al visitarlas. Una portada con URL modificada obtiene una entrada de caché distinta. HTTPS y SHA-256 de los paquetes conservan las comprobaciones anteriores.
- El registro incluye cada fase y los errores de descarga, decodificación y textura. Se guarda como `/data/PSXPloits-Store-boot.log` y, si un USB está disponible, en su raíz. Se conceden permisos de lectura 0644 solo al registro; los archivos de actividad y configuración conservan sus permisos privados. El archivo se reinicia al arrancar: si hay un cierre, cópialo antes de reabrir la tienda.

## 8. Correcciones de v01.08

- **Error 0x80431073:** el cliente HTTP aumenta su límite de cabeceras a 64 KiB antes de enviar peticiones, tanto en el template como en la petición. Si un GET todavía devuelve el error de cabecera demasiado grande, abre una petición nueva con 128 KiB. Se mantiene la misma URL validada, el límite de redirecciones, el offset Range y las verificaciones HTTPS y SHA-256. El pool HTTP pasa de 512 KiB a 1 MiB. No se repiten automáticamente las peticiones POST ni se escriben bytes al PKG hasta recibir y comprobar una respuesta válida.
- **Controles:** cruceta y stick analógico izquierdo. Movimiento instantáneo al pulsar o cambiar de dirección, repetición después de 240 ms y posteriormente cada 85 ms. Zona muerta con histéresis para evitar saltos por el ruido del stick. El bucle consulta el mando con una pausa de 8 ms y redibuja inmediatamente después de una acción; las actualizaciones estáticas se espacian hasta 100 ms para reducir trabajo de SDL. El mando real y su latencia todavía requieren verificación en PS4.
- **Carátulas:** hasta 16 imágenes decodificadas en RAM, con prioridad para la página visible y conservación de las más recientes. Precarga de la siguiente página después de que termine el trabajo pendiente y se estabilice la navegación. No se cargan dos imágenes en paralelo; la cola de PKG mantiene prioridad. Se muestra la nueva portada antes de guardar su caché. Los ficheros opcionales de portadas utilizan un guardado atómico regenerable sin sincronización explícita del disco; los PKG y ficheros de actividad mantienen sus garantías anteriores. Triángulo permite reintentar las portadas que hayan fallado.
- Conserva el Title ID PSXP00001, los recursos de marca, el catálogo remoto, el plugin WordPress 1.4.0, las verificaciones de instalación y la cola. Las descargas fallidas anteriores pueden permanecer en pausa: abre Descargas, selecciónalas y pulsa X para reintentar.
- En esta entrega se ejecutaron las pruebas host de contrato, catálogo, actividad, navegación y PNG/JPEG, incluyendo repetición y zona muerta del mando y selección de página siguiente. Se comprobó la sintaxis de main.cpp y http_client.cpp con declaraciones simuladas. El SDK PS4 no está disponible en este entorno; no se ha compilado ni ejecutado el PKG en una consola, ni se ha medido el aumento de velocidad real. Es necesario probar el servidor que devolvía 0x80431073 en la PS4.

## Diagnóstico de v01.07 (histórico)

- El error CE-34878-0 de v01.06 no tiene causa confirmada porque no se pudo leer el registro original. Sus 451 bytes coinciden con un arranque habitual que acaba en STORAGE_READY, antes de la anterior exploración nativa de apps. Por ello se eliminó esa llamada del arranque automático, se aumentó la pila de los hilos de trabajo y se redujo la memoria de las carátulas.
- Se han ejecutado las pruebas de contrato, catálogo, navegación, actividad, cola, versiones, validación de rango y decodificación real de JPEG y PNG. También se renderizaron once pantallas a 1920×1080 con SDL2 de escritorio, incluyendo una carátula JPEG de ejemplo y un PNG de prueba. Se verificó la sintaxis de main.cpp y http_client.cpp con declaraciones simuladas de PS4. Estas pruebas no sustituyen una compilación con el SDK y una ejecución en consola.
- La API de WordPress de producción no fue accesible desde este entorno; no se pudo probar la entrega HTTP de las carátulas reales. Las pruebas utilizan imágenes locales. No se generó un PKG real aquí porque no hay SDK OpenOrbis completo instalado. Compila en WSL y prueba la 1.07 en tu PS4 antes de publicarla o activar su actualización automática.
- Los controles, llamadas PS4, detección de idioma y BGFT requieren verificación en hardware. No integramos el navegador. Si un nuevo fallo impide arrancar, envía el registro de arranque y el último estado visible. Si las portadas siguen ausentes, envía una foto de la barra inferior de la 1.07.
- Para escritorio con SDL2 de desarrollo, las pruebas de cliente nativo se ejecutan con `make host-tests`. Para reproducir la prueba gráfica (desde el directorio del proyecto):
```bash
mkdir -p build/desktop
c++ -std=c++11 -Isrc $(sdl2-config --cflags) tests/cover_render_smoke.cpp src/store_ui.cpp src/cover_image.cpp src/store_view.cpp src/store_runtime.cpp src/store_activity.cpp src/store_catalog.cpp src/catalog.cpp src/qrcodegen.cpp src/pixel_font.cpp $(sdl2-config --libs) -o build/desktop/render
build/desktop/render "$PWD" "$PWD/build/desktop/psx" "$PWD/tests/fixtures/cover.jpg"
```
- Las imágenes de prueba son locales y no pretenden representar el catálogo de WordPress. La vista usa ejemplos de aplicaciones y enlaces de prueba; estos no se usan en la Store real.

## Licencias
GPL-2.0 para el cliente, según LICENSE. Avisos de FPKGi Native y OrbisShelf MIT, CA MPL-2.0, QR Code generator MIT, stb_image MIT/public domain y fuente rasterizada DejaVu en NOTICE/LICENSES. No se incluye ni utiliza el catálogo de HB-Store del proyecto base.
