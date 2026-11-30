# PhantomCtrl v1.0.3-diagnostic

## Base y verificación

- Release instalada de referencia: `v1.0.0`, commit `37547fe98cbec6564270991374880cead95106ca`.
- Base de los cambios: `origin/main` en `2431ec71307c4e999918f729000b9e90cf09dacf`, rama local `diagnostics/switch-lite-22.5`. La etiqueta usa lógica de conexión y desconexión diferente. Este diagnóstico conserva la conexión única de `main` y su envío de estado neutro con Enabled en OFF.
- Mac de desarrollo: Apple Silicon (`arm64`). La base requiere devkitA64, libnx y utilidades Switch de devkitPro. El overlay usa C++26. El clon limpio de `main` incluye un enlace de libultrahand a una ruta del autor. Se verificó que libultrahand en `f58503071976881ec8c9c4097a7681fe2343a747` contiene el Makefile y los encabezados requeridos.
- Se compilaron desde cero la etiqueta de referencia y el diagnóstico en macOS arm64 en directorios sin espacios. Se usaron devkitA64 GCC 16.1.0-1, libnx 4.12.0-1, switch-tools 1.13.1-1, switch-curl 7.69.1-5, switch-zlib 1.3.1-1 y switch-mbedtls 2.28.10-1. switch-zlib incluye minizip.
- Ambos builds terminaron con mensajes de npdmtool sobre campos omitidos en el JSON original. Se verificó que el NPDM dentro del NSP de diagnóstico declara el ID correcto y que el overlay tiene cabecera NRO. El resultado de las pruebas en consola figura más abajo.

## Resultado de la primera prueba

En firmware 22.5.0, v1.0.1 registró el inicio de SM, HID, HID debug, FS y HDLS sin errores y creó el mando virtual. La tarjeta conservó un `status.ini.tmp` completo con `Attached 1`, pero faltó el primer registro periódico. Se desconoce si el proceso quedó bloqueado o terminó, y si la publicación de estado fue la causa. El usuario confirmó que HOME seguía funcionando y que los controles integrados recuperaban su funcionamiento al salir del juego.

v1.0.2 registra la primera muestra antes de publicar el estado y escribe el registro corto directamente en `status.ini`. El overlay comprueba la línea completa y su antigüedad. La prueba inicial de esta revisión se limita a HOME, con el mando inalámbrico desconectado al inicio y luego conectado. Espera unos segundos en cada estado y recoge el log antes de abrir el juego.

## Pérdida del mando virtual confirmada

El registro de v1.0.2 muestra que el mismo proceso siguió funcionando tras entrar en Cambiar modo de sujeción. HDLS devolvió consulta exitosa con `attached=0` y el envío al handle anterior falló con `0x001c24ca`. Handheld continuó entregando muestras frescas, incluidas muestras con cambios de entrada. Al reiniciar el módulo apareció un handle nuevo y el envío volvió a funcionar. El registro solo contiene lecturas de HOME y del menú del sistema, por lo que queda por verificar qué ocurre dentro de Mario Kart.

En v1.0.3 el módulo deja de enviar al handle cuando HDLS confirma que se perdió. Después de volver a HOME, con el inalámbrico conectado, espera a que el overlay muestre Detached. Cambia Enabled a OFF, espera dos segundos y cambia a ON. Esto solicita un solo attach en la misma sesión. Registra el resultado como `manual_reattach`; el overlay consulta el estado del nuevo handle. Si falla, recoge el log de esa prueba. La versión mantiene el mecanismo de entrada Handheld de la base.

## Partida exitosa en Mario Kart 8 Deluxe

El usuario comprobó que los controles integrados quedaron como jugador 1 y el inalámbrico como jugador 2, con respuesta de ambos. El registro de v1.0.3 incluye dos arranques del módulo. En el primero se perdió el mando virtual y luego apareció un slot mientras HDLS seguía indicando Detached. En el segundo arranque, HDLS creó un handle nuevo (`0x2000000000000004`) y la primera muestra ya tenía dos slots FullKey observados. Esta secuencia encaja con conectar el inalámbrico antes de reiniciar el módulo y después abrir el juego directamente. El log no identifica cuál slot pertenece a cada mando ni marca el momento de abrir Mario Kart.

Durante unos 6 minutos y 40 segundos con ambos slots visibles, el mando virtual permaneció adjunto en todas las consultas registradas. Handheld entregó muestras nuevas con cambios de entrada y los 65 765 envíos a HDLS de ese tramo terminaron sin errores. El log no contiene eventos `manual_reattach`; en la sesión exitosa se observó un nuevo arranque del módulo. El usuario repitió la secuencia recomendada y confirmó que ambos mandos funcionaron sin problemas.

La desaparición del mando virtual al entrar en **Cambiar modo de sujeción** sigue pendiente. El usuario ya había observado el mismo síntoma con la versión original. Para iniciar una partida, conecta el inalámbrico con PhantomCtrl apagado, sal del menú de Mandos, inicia PhantomCtrl desde Sysmodules y abre Mario Kart directamente. La partida local quedó confirmada con los controles integrados como jugador 1 y el inalámbrico como jugador 2.

## Compilar en macOS

Instala [devkitPro pacman](https://github.com/devkitPro/pacman/releases/latest) para macOS y el grupo Switch y las dependencias de libultrahand con `sudo dkp-pacman -Syu switch-dev devkita64-gcc switch-curl switch-zlib switch-mbedtls`. Usa un directorio de compilación **sin espacios**, ya que los Makefiles de devkitPro usan rutas absolutas en sus listas de fuentes. Desde la raíz del clon con los cambios de diagnóstico:

```sh
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
dkp-pacman -Q devkita64-gcc libnx switch-tools switch-curl switch-zlib switch-mbedtls
aarch64-none-elf-gcc --version

stage=$(mktemp -d /tmp/phantom-build.XXXXXX)
rsync -a --exclude=.git --exclude=build --exclude=dist ./ "$stage/"
git clone https://github.com/ppkantorski/libultrahand.git "$stage/libultrahand"
git -C "$stage/libultrahand" checkout f58503071976881ec8c9c4097a7681fe2343a747
env MAKE=/usr/bin/make /usr/bin/make -C "$stage" clean LIBULTRAHAND="$stage/libultrahand"
env MAKE=/usr/bin/make /usr/bin/make -C "$stage" dist LIBULTRAHAND="$stage/libultrahand"
```

La receta prepara `$stage/dist` con `exefs.nsp`, `toolbox.json` y `PhantomCtrl.ovl`. El ID esperado es `0100000000504843`, tal como figura en el JSON del NPDM, en el gestor y en la ruta de instalación. En el ZIP preparado se verificaron el ID y su rango en el `main.npdm` incluido en el NSP. Conserva las versiones que imprimió la compilación junto al paquete.

## Instalar y probar

1. Detén el módulo y monta la microSD. Guarda copias de `exefs.nsp`, `PhantomCtrl.ovl`, `toolbox.json`, `flags/boot2.flag` si existe, y `/config/phantomctrl/`. Si ya existe `debug.log`, archívalo para empezar con un registro limpio.
2. Copia juntos el NSP y el overlay de `dist/`, respetando sus rutas. Conserva el `toolbox.json` existente si registra el mismo ID. Mantén la carpeta auxiliar `PhantomCtrl-manager` si la usas con Sysmodules. Para controlar manualmente el arranque durante la prueba, mueve temporalmente `boot2.flag` fuera de la microSD.
3. Haz una prueba portátil con el módulo apagado. Actívalo sin mando externo, espera al menos dos segundos y pulsa botones y mueve ambos sticks. Conecta el inalámbrico, repite los mismos movimientos y anota qué responde en cada mando.
4. Entra en **Mandos → Cambiar orden de sujeción** y observa si el overlay pasa a `Detached`, `Error` o `No data`. Abre Mario Kart 8 Deluxe directamente, selecciona dos jugadores y prueba acelerar, frenar y girar de forma independiente. Desconecta y reconecta el inalámbrico una vez.
5. Detén el módulo o apaga ordenadamente la consola. Copia `/config/phantomctrl/debug.log` y anota el orden de las pruebas y lo observado. Si hay un bloqueo, reinicia y pasa a la restauración.

## Leer el registro

- `loops` y `tick` confirman que el proceso estaba activo al tomar la muestra. `handheld_n`, `fresh`, `empty` y `input_changes` muestran si había muestras Handheld nuevas y si cambiaban al accionar los controles. `attrs` registra los atributos de la última lectura.
- `attached` viene de la consulta HDLS. El valor `-1` indica que falta una consulta válida. `sent`, `send_failures`, `first_send_error` y `last_send` resumen los intentos de inyección. `styles_hh_1to8` muestra cambios en los estilos registrados. El conteo **Observed slots** puede incluir el mando virtual.
- `status.ini` se publica aproximadamente cada segundo. El overlay indica `No data` si el registro falta, es incompleto o tiene más de cuatro segundos. El registro de diagnóstico se escribe aproximadamente cada dos segundos y tiene un tope de 128 KiB. Si falla el montaje o la escritura, se intenta emitir el mensaje con `svcOutputDebugString`; para recuperarlo hace falta un capturador de depuración. La API pública `hidInitializeNpad` devuelve void y libnx puede terminar el proceso si falla la activación. Una entrada `hidInitializeNpad begin` sin la línea de configuración posterior ayuda a localizar ese punto.
- La prueba conserva los estilos de la base y consulta su configuración. Una prueba posterior de estilos explícitos se puede hacer con el registro de referencia disponible.

## Restaurar

Detén PhantomCtrl. Si arranca automáticamente y causa un bloqueo, retira `boot2.flag` desde el montaje de la microSD en Hekate. Restaura el NSP, el overlay, los ajustes de PhantomCtrl y el estado original de la bandera de arranque. Puedes archivar `debug.log` y retirar `status.ini` y `status.ini.tmp` una vez terminadas las pruebas. Tras reiniciar, comprueba que vuelve el funcionamiento portátil original.
