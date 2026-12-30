# Actualizaciones de Enlace

El iniciador escrito en Blood toma las decisiones de versión antes de que arranque el motor. Los adaptadores C usan curl del sistema para HTTPS y libhydrogen para comprobar las firmas. No se ejecutan scripts remotos. La aplicación no instala servicios, no se inicia al encender el equipo y no consulta GitHub durante el uso compartido.

## Inicio

Abre la terminal en la carpeta extraída. Usa la IPv4 del otro equipo con `iniciar.exe` en Windows, `./iniciar-mac` en Apple Silicon o `./iniciar-mac-intel` en Intel. En Linux el iniciador arranca el diagnóstico de red. La IP de la pareja se pasa al motor local. A GitHub se le pide únicamente el descriptor de plataforma y, si hay una versión posterior, su binario.

- Al ejecutar el iniciador sin opciones se busca la última versión estable en [GitHub Releases](https://github.com/GeovannyGil/enlace/releases).
- `--offline` después de la IP selecciona el motor firmado local más reciente sin usar GitHub.
- `--previous` después de la IP inicia el motor anterior por una vez. Se necesita haber instalado al menos una actualización con este iniciador.

Cada instalación tiene dos ubicaciones de motor. Por ejemplo, en Windows son `enlace.exe` y `enlace-b.exe`, cada una con su archivo `.sig`. Se ejecuta la copia válida con mayor número de versión. El motor en uso no se sustituye. Si falla la descarga o se interrumpe un cambio de archivos, el iniciador vuelve a verificar ambas ubicaciones. Abre una sola instancia en cada equipo. Mantén la carpeta en un directorio privado con permisos de escritura del usuario.

La firma del proyecto autentica un descriptor binario de 128 bytes con contexto, plataforma, versión y resumen de contenido. Las primeras 64 posiciones incluyen el identificador de formato, versión, plataforma y resumen. Las últimas 64 contienen la firma de libhydrogen. La clave pública está en `motor/channel.h`. La clave privada de publicación es independiente de `enlace.key`. La firma del proyecto no equivale a Authenticode o la notarización de Apple. Descarga el iniciador inicial desde una fuente de confianza. Para cambiar su clave de confianza o actualizar el iniciador hay que instalar un paquete nuevo.

## Mantener el canal

En Linux con Blood 0.0.27, Clang 19, Zig 0.15.2, Python 3.10+ y un compilador C, cambia la versión de tres componentes en `motor/package.blood` y el texto de bienvenida en `motor/native.c`. Para verificar el flujo completo usa una clave de prueba efímera con `python3 tests/updates.py`. La prueba simula distintas versiones sin usar la clave real.

```sh
(cd motor && blood check && blood test && blood lint)
python3 tests/burst.py
python3 tests/integration.py
python3 tests/updates.py
./scripts/cross.sh
python3 scripts/package.py /ruta/privada/canal.secret
```

El empaquetador comprueba que la clave corresponde a este canal. Conserva una copia de seguridad privada de la clave de firma fuera del repositorio. Nunca la distribuyas entre los clientes ni la incluyas en los artefactos.

Para una nueva versión estable, publica en GitHub Releases una etiqueta `vX.Y.Z` que coincida con la versión incluida en los archivos firmados. Prepara primero un borrador y adjunta el ZIP, SHA256SUMS.txt, los cuatro motores (`enlace.exe`, `enlace-mac`, `enlace-mac-intel`, `enlace-linux`) y sus cuatro firmas con extensión `.sig`. Publica como última versión solo cuando hayas verificado el conjunto completo. Los commits intermedios no se instalan.

Para crear un canal independiente, compila `tools/sign.c` junto con `motor/vendor/hydrogen.c` y ejecuta la herramienta con `init /ruta/privada/nueva.secret`. La salida estándar es la cabecera pública del nuevo canal. Cambia también la URL de `motor/update.c` y distribuye tu propio iniciador. Un nuevo par de claves no permite actualizar automáticamente instalaciones que confíen en la clave anterior.
