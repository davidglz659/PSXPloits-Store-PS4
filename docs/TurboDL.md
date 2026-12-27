# TurboDL dentro de PSXPloits

La versión 1.28 utiliza únicamente el motor de descarga. Se ha adaptado a C++11 el código de [TurboDL de regalstreak](https://github.com/regalstreak/turbodl/tree/1a9975d9b7b756a7e5914fed91c72bcb653bfc1e), revisión `1a9975d9b7b756a7e5914fed91c72bcb653bfc1e`. La [licencia MIT](../LICENSES/TurboDL-MIT.txt) se incluye en el ZIP y en el PKG. Se mantienen los demás avisos del proyecto en NOTICE, LICENSE y LICENSES.

## Transferencia

El código de [dl.c](https://github.com/regalstreak/turbodl/blob/1a9975d9b7b756a7e5914fed91c72bcb653bfc1e/src/dl.c) se adapta en `src/turbodl_download.cpp`. La cola de PSXPloits proporciona un trabajo a la vez. Se reparte en intervalos y se asignan a trabajadores pthread. La primera petición utiliza un intervalo útil para detectar soporte HTTP 206. El máximo de tres lectores y los bloques de 2 MiB limitan los búferes de contenido a unos 6 MiB, además de las pilas y las estructuras de red. Se conserva la validación TLS de PSXPloits.

Se comprueban los límites exactos de cada respuesta. El orden de escritura coincide con el orden del archivo aunque las conexiones terminen en otro orden. El tamaño de un archivo parcial sigue representando los bytes contiguos recuperables. No se reserva de antemano el tamaño completo. Las respuestas HTTP 200 a una petición por intervalos llevan a la ruta de un único flujo. Los fragmentos truncados admiten hasta tres intentos. El archivo completo debe superar las verificaciones del catálogo.

## Descargas y archivos locales

La tienda guarda los archivos parciales en su directorio privado. Tras verificar el contenido, publica el PKG en `/data/pkg/` y coloca el aviso de GoldHEN en la cola de la interfaz. Cada aviso hace referencia a un archivo concreto. El escaneo de archivos existentes no repite los avisos.

La eliminación utiliza el mismo hilo de trabajo que el escaneo y la descarga. La tienda comprueba el identificador, la versión, el tamaño, el nombre de archivo que generó y el SHA-256 antes de borrar. La lista se actualiza al terminar. El historial conserva la descarga y añade el borrado. El plugin de WordPress recibe eventos de descarga cuando las estadísticas están activadas.
