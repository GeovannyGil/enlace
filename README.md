# Enlace 0.3 · prototipo de teclado y puntero compartidos

El Mac está a la izquierda y el PC a la derecha. El teclado y el ratón se conectan a Windows. El trackpad permanece en el Mac. Se necesita una pantalla principal por equipo, una red local privada e IPv4. La conexión entre equipos usa UDP, independientemente de si tus periféricos son USB o Bluetooth.

**Estado experimental.** Se ha probado el motor en Linux con entrada simulada. Los ejecutables de Windows x64 y macOS 15+ para Apple Silicon e Intel se han compilado desde Linux. Falta validarlos con equipos físicos. No están firmados por un editor de confianza ni notarizados. Si tu sistema impide abrirlos, puedes compilar desde las fuentes. Evita desactivar las protecciones del sistema.

## Instalación y actualizaciones

Descarga [Enlace desde la última versión publicada](https://github.com/GeovannyGil/enlace/releases/latest). Elige el ZIP de Enlace que contiene los ejecutables. Los archivos automáticos «Source code» solo contienen las fuentes.

1. Si vienes de 0.1 o 0.2, vuelve al equipo local con F12, detén ambos procesos con Ctrl+C y conserva la carpeta anterior como respaldo.
2. Descomprime el ZIP en una carpeta de usuario con permiso de escritura en cada equipo. Si ya están emparejados, **copia tu propio archivo local `enlace.key` a la carpeta nueva en cada equipo, sin regenerarlo**. Nunca compartas esa clave en GitHub. Tanto la raíz como las subcarpetas la ignoran.
3. Abre una terminal en la carpeta nueva. Para activar el control utiliza los comandos de la sección «Activar el control». Si es la primera instalación, sigue antes los pasos de emparejamiento y prueba de red.
4. Al iniciar con `iniciar`, cada equipo consulta GitHub Releases por HTTPS. Verifica la firma del motor de su plataforma y comprueba si hay una versión más reciente. Si GitHub no responde, utiliza la copia local verificada. No se interrumpe una sesión para instalar nada.

El iniciador requiere el curl del sistema y funciona sin cuenta de GitHub. Con `--offline` después de la IP se omite la consulta. Con `--previous` se inicia por una vez el motor anterior si está disponible. Si falla una actualización, cierra ambos programas y usa esa opción. El iniciador y las instrucciones del paquete se renuevan manualmente si cambian. Ejecutar el motor directamente omite las actualizaciones. Más información en [ACTUALIZACIONES.md](ACTUALIZACIONES.md).

## Qué ocurre al moverte

| Acción | Resultado previsto |
|---|---|
| Escribes en Windows sin cruzar | Windows recibe las teclas originales. El programa no instala el gancho de teclado en este estado. |
| Mueves el ratón por el borde izquierdo de Windows | El cursor entra por la derecha del Mac. El teclado y el ratón pasan a controlar el Mac. |
| Mueves el ratón de vuelta por la derecha del Mac | El control vuelve al PC. |
| Usas el trackpad del Mac y cruzas a la derecha | El puntero, clics, desplazamiento y teclado del Mac controlan Windows. El Keychron sigue siendo local en Windows. |
| Con el trackpad vuelves por la izquierda de Windows | El Mac recupera su entrada local. |
| Pulsas F12 en el equipo que envía | Recuperas el control local. En el Mac puede hacer falta Fn+F12. |
| Se corta la conexión | Tras 500 ms sin paquetes válidos, el proceso intenta soltar la entrada remota y termina. Reinicia ambos extremos. |

Cruza sin mantener pulsados botones ni modificadores. Tras volver, mueve el cursor unos píxeles hacia el centro antes de cruzar otra vez. En Windows puede quedar visible un cursor local estacionado mientras controlas el Mac.

## Primera prueba, sin permisos de teclado

1. Cierra Deskflow u otros programas que controlen el mismo borde. Descomprime el paquete en ambos equipos. En cada terminal entra en la carpeta descomprimida. Usa la misma carpeta de trabajo para todos los comandos del equipo.
2. Consulta la IPv4 de cada máquina en los ajustes de red. En estos ejemplos **192.0.2.2 es Windows** y **192.0.2.1 es el Mac**. Sustituye ambas direcciones por las tuyas.
3. En PowerShell de Windows genera la clave **una sola vez**.

```powershell
.\enlace.exe keygen
```

4. Transfiere el archivo `enlace.key` al Mac por un medio privado, por ejemplo una memoria USB, y déjalo junto al ejecutable. Quien tenga la clave y acceso a la red podría enviar entradas. No la publiques, no la subas al repositorio y no abras puertos en el router.
5. En Terminal del Mac inicia el eco. Si en «Acerca de este Mac» aparece Intel, sustituye `enlace-mac` por `enlace-mac-intel` e `iniciar-mac` por `iniciar-mac-intel` en todos los comandos. En equipos con chip M1 o posterior usa `enlace-mac`.

```sh
chmod +x ./enlace-mac ./iniciar-mac
chmod 600 enlace.key
./enlace-mac echo 192.0.2.2
```

6. En Windows mide 300 viajes de ida y vuelta.

```powershell
.\enlace.exe probe 192.0.2.1
```

Un valor de 1000 equivale a 1 ms. Si p50 es bajo y p99 mucho mayor, hay picos ocasionales. Repite por Ethernet y por wifi, con y sin otras descargas. Los intercambios sin respuesta a los 30 ms se cuentan aparte. El resultado mide el transporte, incluido el cifrado y la espera del sistema. No incluye el ratón ni el refresco de la pantalla. Cierra el eco con Ctrl+C en el Mac.

## Activar el control

En el Mac concede al proceso que lo ejecuta los permisos de **Accesibilidad** y **Monitorización de entrada** en Ajustes del Sistema → Privacidad y seguridad. Si utilizas Terminal, puede ser necesario cerrarlo y abrirlo de nuevo. Puedes retirar los permisos al terminar. En Windows utiliza una sesión normal. Si el firewall pregunta, limita la autorización a la red privada y a la IP del otro equipo. Windows recibe en UDP 40311 y 40313. El Mac recibe en 40312 y 40314.

Inicia los dos comandos con menos de un minuto de diferencia. En el Mac ejecuta

```sh
./iniciar-mac 192.0.2.2
```

En Windows ejecuta

```powershell
.\iniciar.exe 192.0.2.1
```

Espera a ver «Conectado» en ambos. Prueba primero con un documento vacío en TextEdit. Cruza al Mac, escribe, selecciona texto, copia y pega, abre Raycast y vuelve con F12. Después prueba el trackpad hacia Windows. Para salir recupera el control y pulsa Ctrl+C en la terminal local. Si un equipo ya terminó, el otro debería salir por tiempo de espera.

### Atajos de este perfil

| Desde Windows hacia el Mac | En el Mac |
|---|---|
| Ctrl izquierdo + C / V / X / Z | ⌘ C / V / X / Z |
| Windows izquierda o derecha | Comando del mismo lado |
| Ctrl derecho + C | Control + C, útil en la terminal |
| Alt izquierdo + Espacio | ⌥ Espacio, con Raycast ya configurado |
| Alt + Tab | ⌥ Tab. Usa Windows + Tab para ⌘ Tab. |

En sentido inverso, Comando izquierdo envía Ctrl izquierdo y Comando derecho envía Windows. En cada equipo el teclado físico que trabaja localmente conserva sus funciones habituales. La conversión opera por tecla y no inspecciona qué aplicación está abierta.

**Límites.** Copiar y pegar opera dentro del equipo de destino. No se comparte el contenido del portapapeles. No se transmite vídeo. Se envía el desplazamiento en dos ejes que macOS entrega al programa. No se emula un dispositivo Windows Precision Touchpad ni se envían gestos de tres dedos o pellizcos. La tabla inicial de teclas está orientada a ANSI. Hay que validar ISO español, AltGr, teclas muertas, teclas multimedia, repeticiones y caracteres compuestos. Algunas combinaciones reservadas, pantallas de inicio de sesión y ventanas elevadas quedan fuera del alcance. La geometría se lee al inicio. Reinicia si cambia la resolución.

## Código y pruebas

El programa arranca en [motor/main.blood](motor/main.blood). La lógica está en [session.blood](motor/session.blood), [keys.blood](motor/keys.blood) y [lib.blood](motor/lib.blood). Las llamadas de bajo nivel a la red, al cifrado y al sistema están en C. Consulta [el diseño y las referencias](DISENO.md).

Instala [Blood 0.0.27](https://github.com/anomalyco/blood/releases/tag/v0.0.27) y sus requisitos de plataforma. En Windows se necesita LLVM y Visual Studio Build Tools con el SDK de Windows. En Apple Silicon usa las herramientas de Xcode. En Linux x64 usa Clang 19. Desde la raíz del código ejecuta

```sh
cd motor
blood check
blood test
blood lint
blood build motor.main --release -o ../enlace
```

En Windows cambia la última salida por `../enlace.exe`. El ejecutable de Linux solo ofrece `keygen`, `probe` y `echo`. La prueba de ráfagas se ejecuta con `python3 tests/burst.py`. La prueba integral para Linux se ejecuta desde la raíz con `python3 tests/integration.py`. Requiere Python 3, Blood y los puertos UDP locales libres. El auxiliar `scripts/cross.sh` genera los motores y los iniciadores para los cuatro destinos desde Linux con Blood 0.0.27, Clang 19 y Zig 0.15.2 como enlazador cruzado.

Código propio bajo licencia MIT. La carpeta `motor/vendor` contiene libhydrogen bajo ISC. Los avisos de las herramientas se incluyen en `licencias`.
