# Por qué funciona así

## Qué significa escribirlo en Blood

Escribir en Blood y generar un programa nativo son decisiones compatibles. Blood compila el programa para la CPU y el sistema operativo elegidos. Cada equipo ejecuta su propia versión. La compilación ocurre antes de usar el ratón. El programa en marcha no necesita Zig, Python, un intérprete de Blood ni un proceso auxiliar. Python solo se usa en la prueba integral.

[Switchblade](https://github.com/anomalyco/switchblade/tree/f021459d8a532d4660dd7c1c6840ac8908ed1fd5) es un ejemplo del equipo de OpenCode. Comparte [la lógica de atajos](https://github.com/anomalyco/switchblade/blob/f021459d8a532d4660dd7c1c6840ac8908ed1fd5/src/input/hotkeys.blood) y tiene código específico por plataforma y distintas recetas de compilación. Blood permite [llamar a funciones de C directamente](https://github.com/anomalyco/blood/blob/v0.0.27/docs/guide/ffi.md). El [estado de los destinos](https://github.com/anomalyco/blood/blob/v0.0.27/docs/targets.md) varía, especialmente en Windows.

En Enlace, Blood mantiene la sesión y el protocolo, elige el destino, calcula la posición, confirma entregas, traduce las teclas y calcula los percentiles. C conecta esa lógica con Win32, Quartz, el reloj, los sockets y libhydrogen. Las llamadas cruzan una interfaz de funciones dentro del mismo proceso. Los programas del sistema y la red siguen introduciendo esperas. Para saber qué pesa más hay que medirlo.

## Por qué importa el destino

El programa conoce el destino porque controla el cruce de borde. No necesita inspeccionar ventanas ni leer el texto que escribes. El ejemplo concreto es el Keychron.

1. **Windows local.** Solo se observa el borde con el ratón. Win32 entrega las teclas a la aplicación. El gancho de teclado se instala al cruzar.
2. **Mac remoto.** El evento se consume en el origen. Blood traduce, por ejemplo, Ctrl izquierdo a Comando. El receptor genera los eventos con Quartz. Los eventos generados se marcan para evitar que vuelvan a entrar en el circuito.
3. **Regreso.** Se retira el gancho, se repone el puntero y se sueltan las teclas remotas. Si dos teclas corresponden al mismo Comando, la liberación espera a que se suelten las dos.

La dirección inversa también requiere traducción de los códigos físicos, incluso cuando no cambia la intención del atajo. El trackpad entrega desplazamiento y movimiento ya interpretados por macOS. La conversión de scroll usa un factor inicial de tres unidades de rueda por punto. Es un parámetro a calibrar con el hardware real. El proceso no guarda un historial de teclas ni las imprime en la consola.

## Qué se está probando frente a otras soluciones

- [Deskflow desactiva la espera de TCP](https://github.com/deskflow/deskflow/blob/f9db2f5d1c0c052c39f6ecb257d1f1b244fcae84/src/lib/net/TCPSocket.cpp#L283-L285). Su [protocolo](https://github.com/deskflow/deskflow/blob/f9db2f5d1c0c052c39f6ecb257d1f1b244fcae84/src/lib/deskflow/ProtocolTypes.h) distingue teclas, movimientos y botones. Un flujo ordenado puede esperar a que llegue un paquete perdido antes de entregar datos posteriores. Es una hipótesis a contrastar en esta red. No conocemos la causa de los tirones actuales.
- [Lan Mouse](https://github.com/feschber/lan-mouse#encryption) usa DTLS. Es otro ejemplo de transporte con datagramas para compartir teclado y ratón.
- [Pontella](https://x.com/pa_ell0/status/2137990390401716255) aborda el uso de monitores por red. Esta prueba se limita al control cuando ya puedes ver las dos pantallas.

El experimento envía datagramas UDP con posición absoluta y desplazamiento acumulado. Una posición posterior reemplaza una anterior. La misma trama incluye una ventana de hasta 16 transiciones de teclas, botones y cambios de control pendientes. El receptor procesa cada identificador una sola vez. Los clics llevan su posición. La salida conserva el último total de scroll. Se reenvía tras unos 6 ms si aún faltan confirmaciones y antes si hay otro evento. Esos 6 ms no se añaden de forma deliberada al primer envío.

En reposo se intercambian señales de actividad cada 50 ms. Si se llena la ventana o la cola de eventos, se termina la sesión para recuperar el control. Una pausa del proceso puede retrasar el temporizador de 500 ms. La ruta de movimiento no usa predicción ni interpolación. Con pérdida se pueden saltar posiciones intermedias y durante una congestión sostenida puede haber tirones. UDP por sí mismo no garantiza una mejora.

Cada equipo usa una clave compartida de 32 bytes y un identificador aleatorio de sesión. Se usa [libhydrogen](https://github.com/jedisct1/libhydrogen/tree/552f78fa3c23b676a858cf7914e91187ff339427) con su función secretbox, contextos separados para diagnóstico y control, eco de sesión y números de secuencia. El formato binario es específico de esta versión, de orden little-endian. La cabecera mide 72 bytes antes del cifrado y cada transición ocupa 16. La clave reside en un archivo local. No hay emparejamiento visual, rotación automática ni auditoría independiente. Úsalo únicamente entre equipos propios en una red privada y evita introducir credenciales durante la prueba.

## Cómo decidir si realmente mejora

| Prueba | Qué observar |
|---|---|
| Eco por Ethernet y wifi, tres rondas cada uno | p50, p95, p99, máximo y respuestas ausentes. Un p99 alto identifica pausas que una media puede ocultar. |
| Mismo ratón y velocidad de sondeo, con Deskflow y Enlace por separado | Filma con cámara rápida el movimiento físico y la pantalla. Cuenta fotogramas hasta la primera respuesta y huecos mientras el movimiento físico es continuo. |
| Arrastrar una ventana, selección larga y scroll en dos ejes | Saltos, cambios bruscos de velocidad, pérdida de clics y sentido de la rueda. |
| Ctrl+C, Ctrl+V, Raycast y F12 | Comprueba qué aplicación recibe cada tecla y que no quedan modificadores activos al regresar. |
| Cortar la red durante un arrastre de prueba | Comprueba que se recupera el puntero y se suelta el botón. Hazlo en un documento desechable. |

A 240 fps cada fotograma representa unos 4,17 ms. Un monitor de 60 Hz renueva la imagen cada 16,67 ms. El sondeo de un ratón de 125 Hz aporta hasta unos 8 ms de espera antes de la captura. Un RTT bajo no elimina esas esperas. Conviene probar el Keychron por cable y separar las mediciones del enlace inalámbrico de las del programa.

## Verificación en Linux

Doce pruebas de Blood cubren geometría, equivalencia de teclas, sesión, orden, confirmaciones y conservación del scroll. La prueba de integración enlaza las mismas funciones de sesión y cifrado con dos adaptadores simulados. Descarta la primera transición y cada quinto envío, duplica los demás y desconecta un lado con una tecla pulsada. Comprueba la secuencia recibida y la liberación. Solo la prueba con datos sintéticos imprime eventos. Esta prueba no reproduce el planificador de Windows, los permisos de macOS ni las sensaciones de uso del trackpad.

## Enlace 0.2 · recuperar el movimiento tras una pausa

Una iteración lee hasta 32 datagramas disponibles sin esperar a que se llene el lote. Aplica las transiciones confirmables en orden y usa la posición asociada a cada tecla, botón y desplazamiento. Solo la última posición pendiente se entrega al terminar el lote. Cuando una fila de movimientos se interrumpe, se programan dos envíos de refuerzo con el estado actual, el primero tras unos 4 ms y el segundo unos 8 ms después si no hay más tráfico. Los tiempos son objetivos de planificación. Si llegan otras entradas se envían enseguida. Hay más tráfico y más activaciones del procesador durante la interacción. Windows solicita temporalmente resolución de temporizador de 1 ms durante el control remoto. El hilo del Mac solicita prioridad de trabajo interactivo.

La prueba `tests/burst.py` simula una pausa de 24 ms tras la entrada, con 24 paquetes pendientes y un arrastre de prueba. La versión 0.1 aplicó 24 posiciones tras la pausa. En 0.2 se aplicaron las tres posiciones necesarias para pulsar, soltar y finalizar. Esta comparación usa una fuente de tiempo simulada con el bucle real de Blood. Mide la acumulación, no la latencia física ni la red del usuario. No corrige la ausencia de información durante una interrupción y puede omitir puntos intermedios de un trazo.

### Qué significa ENLACE RX

Cada emisor codifica un tiempo monotónico relativo en microsegundos y un contador circular de 16 bits dentro del número de serie. El orden crece y se conserva el formato anterior del paquete. Usa 0.2 en ambos lados para obtener el resumen completo. Cuando se devuelve el control, el receptor imprime una línea con estos campos.

| Campo | Interpretación |
|---|---|
| muestras y con_reloj | Intervalos entre paquetes aceptados durante el control y cuántos tienen datos de tiempo del emisor. |
| saltos_seq | Números de secuencia omitidos. Pueden deberse a descarte, pérdida o reordenación. |
| retrasos_12ms | Intervalos de recepción al menos 12 ms más largos que el intervalo de envío correspondiente. |
| extra_max_us | Mayor exceso de tiempo entre envíos y lecturas. Puede incluir la red, la espera del sistema y el propio bucle receptor. |
| lote_max | Máximo de datagramas leídos en una vuelta durante la recepción, incluidos los duplicados válidos. |
| inyeccion_max_us | Tiempo máximo empleado en una llamada para publicar una posición en el sistema. El refresco de pantalla ocurre aparte. |

Los relojes no necesitan estar sincronizados. Los intervalos se comparan por diferencia, por lo que una pausa antes de enviar desde Windows puede no destacar. Un exceso de tiempo por sí solo no identifica al wifi como causa. Se imprimen métricas agregadas al salir, sin escribir un archivo de actividad.
