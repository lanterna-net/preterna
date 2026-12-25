# Preterna

Un homebrew de Switch para cambiar la consola de **modo Nintendo** a **modo Lanterna**, y volver, con un botón.
Así ya no hace falta que nadie te pase archivos para la SD.

- **Modo Lanterna**: la consola se conecta al servidor de pruebas Lanterna para jugar en línea
  Super Smash Bros. Ultimate y Mario Kart 8 Deluxe con los amigos de Sagaz, en Switch o en
  [Citron Lanterna](https://github.com/lanterna-net/citron-lanterna).
- **Modo Nintendo**: todo queda como estaba antes de activar Lanterna.

## Antes de empezar

- Una Switch con **Atmosphère** (mejor en emuMMC).
- **Tu cuenta de Lanterna.** Créala en <https://57.156.67.83/> con el código de invitación que
  te pasa Sagaz. Puedes hacerlo desde el teléfono o la PC, con cualquier internet.
- Los juegos en la misma versión que los de los demás: **SSBU 13.0.5** y **MK8D 4.0.1**.

## Activar el modo Lanterna

1. Descarga `preterna.nro` de [Releases](../../releases/tag/latest) y cópialo en la carpeta
   `switch/` de la SD.
2. En la consola, abre el menú de homebrew (el Álbum) y entra en **Preterna**.
3. Elige **Cambiar a Lanterna**: te mueves con el joystick o la cruceta, **A** elige y **B** vuelve.
   La app:
   1. descarga la lista de servidores de Lanterna y le pone delante una línea que deja dentro de
      la consola cualquier otro nombre de Nintendo;
   2. prepara el almacén de certificados **con los de tu propia consola** y le añade la CA de
      Lanterna;
   3. guarda lo que tenías en `switch/preterna/respaldo/`;
   4. escribe los archivos nuevos.
4. **Reinicia la consola.** Al terminar, la app te pregunta: **A** reinicia ahora, **B** lo deja
   para después. Atmosphère solo lee estos archivos al arrancar.
5. Vincula tu cuenta de Lanterna:
   1. Ajustes del sistema → Usuarios → **Añadir usuario** → **Importar datos de usuario desde
      otra consola**.
   2. Responde: **no tengo** la consola donde está el usuario → la cuenta **sí** estaba vinculada
      → **Vincular cuenta Nintendo**.
   3. Sale un farol con un código QR. Escanéalo con la cámara del teléfono, entra con tu
      **correo** de Lanterna, mira que el código sea el mismo en las dos pantallas y toca
      **Sí, es mía**. La consola entra sola.
      - Sin teléfono: en esa misma pantalla de la consola, escribe tu usuario o tu correo de
        Lanterna y tu contraseña.
      - El código dura 10 minutos. Si vence, pide otro ahí mismo.
   4. Usa ese usuario nuevo para jugar.
6. Abre el juego y entra en línea: en SSBU, **En línea → Arenas**; en MK8D, **Juego en línea**.

Cada vez que abres Preterna en modo Lanterna, la app le pide al módulo ssl de la consola (el que
usan los juegos) que verifique el servidor. **Listo** (verde) quiere decir que la consola lo
acepta; **Revisar** (rojo), que no: mira [Si algo falla](#si-algo-falla).

**Cambiar bandera** elige el país que los demás ven junto a tu nombre en Mario Kart 8 Deluxe.
No pide cuenta ni contraseña. Cierra el juego y vuelve a entrar para que se aplique; no hace falta
reiniciar la consola. Solo funciona con la versión 4.0.1 y no cambia el país de tu cuenta.

Por si ocurren cambios en el servidor, vuelve a abrir la app y elige **Actualizar
servidores**. La app te pregunta si reiniciar.

## Actualizar la app

Al abrirse, Preterna mira en GitHub si hay una versión nueva y te pregunta: **A** la instala y la
app se vuelve a abrir, **B** lo deja para otro día. Solo reemplaza su propio `.nro`, y solo si lo
descargado coincide con el SHA-256 de la versión publicada. Las versiones 1.1.1 y anteriores no lo
traen: hay que copiar esta a mano una vez.

## SSBU Online Deluxe

[SSBU Online Deluxe](https://github.com/saad-script/ssbu-online-deluxe) es un mod que baja el lag de
Smash en línea. Con el modo Lanterna activo, Preterna te pregunta al abrirse si quieres
**instalarlo** (si tienes Smash y no el mod) o **actualizarlo** (si salió una versión nueva). Queda
adaptado a Lanterna, para Quickplay y para arenas. Si dices **Más tarde**, no vuelve a preguntar
hasta la siguiente versión.

En **SSBU Online Deluxe** está su menú:

- **Instalar**: instalarlo, actualizarlo o volver a instalarlo. Todo se descarga de las páginas de sus autores
  en GitHub. Se cambian todos los archivos o ninguno, y los de antes quedan en
  `switch/preterna/respaldo-deluxe/`. Cierra Smash antes.
- **Overclock**: activar o apagar el del mod. Viene **apagado**.
- **Desinstalar**: quitar el mod. Tus otros mods de Smash se quedan.

Para jugar con sus opciones, los demás también necesitan el mod, en la misma versión.

### El overclock

- En las partidas sube el procesador a 1785 MHz y la gráfica a 921 MHz. La RAM se queda en 1600 MHz,
  su velocidad oficial. Calienta más y gasta más batería.
- Usa el módulo de [Horizon OC](https://github.com/Horizon-OC/Horizon-OC), **sin** su `hoc.kip` ni su
  `exosphere.bin`: son los que suben la RAM, que puede dañar los datos de la SD, y los que cambian el
  arranque de la consola.
- **Es experimental.** Si la consola da error al arrancar después de activarlo, apágala, pon la SD en
  la PC y borra estos dos archivos:
  - `atmosphere/contents/00FF0000636C6BFF/flags/boot2.flag`
  - `atmosphere/contents/00FF0000BEEFB001/flags/boot2.flag`
- Si ya tienes sys-clk, quítalo antes. Si ya tienes Horizon OC completo, Preterna no lo toca.

## Volver al modo Nintendo

1. Abre **Preterna** y elige **Volver a Nintendo**.
   - La app borra sus archivos y devuelve los tuyos desde `switch/preterna/respaldo/`.
   - Si no tenías una lista para este modo, deja una que bloquea todos los nombres de Nintendo.
     Con Atmosphère la consola nunca habla con Nintendo, para que no la baneen. Para jugar en
     los servidores de Nintendo, arranca el sistema original.
2. **Reinicia la consola.** La app te lo pregunta.

Si algo no se pudo restaurar, la app lo dice y deja tu respaldo en `switch/preterna/respaldo/`.

## Qué cambia exactamente

Cuatro cosas de la SD, que Atmosphère lee al arrancar, y las opcionales: la bandera, Online Deluxe y su overclock.

| Qué | Dónde | Para qué |
| --- | --- | --- |
| Lista de servidores | `atmosphere/hosts/emummc.txt` (o `sysmmc.txt` si arrancas en sysMMC) | Primero deja dentro de la consola (`127.0.0.1`) todo nombre que contenga "nintendo". Después manda al servidor de Lanterna los que este atiende. Ningún nombre de Nintendo sale a internet. |
| Almacén de certificados | `atmosphere/contents/0100000000000800/romfs/` | Agrega la CA de Lanterna a la lista de confianza de la consola. Atmosphère normal no se la entrega al módulo ssl, por eso existe la fila siguiente. |
| Certificados | `atmosphere/exefs_patches/preterna-certificados/` | Deja que la consola acepte el servidor de Lanterna (sin esto sale 2123-0308 y "Revisar"). Es el mismo parche `disable_ca_verification` que usaban Prelude y OpenPak. **La consola deja de verificar certificados** mientras usas Atmosphère: evita jugar en redes que no conoces, como un wifi público. Tu sistema original no cambia. Vale para los sistemas 22.5.0, 23.0.x, 23.5.0 y 23.6.0. **Volver a Nintendo** lo borra. |
| Navegador de la consola | `atmosphere/nro_patches/preterna-navegador/` | Deja que se abra la página para vincular tu cuenta (sin esto sale el error 2810-1819). **El navegador de la consola deja de verificar certificados** mientras usas Atmosphère: no escribas ahí contraseñas de otros sitios. Vale para los sistemas 22.5.0, 23.0.x, 23.5.0 y 23.6.0. **Volver a Nintendo** lo borra. |
| Bandera (opcional) | `atmosphere/exefs_patches/preterna-bandera/` | Un parche de 119 bytes que solo se aplica a Mario Kart 8 Deluxe 4.0.1. **Volver a Nintendo** lo borra. |
| SSBU Online Deluxe (si lo tienes) | `atmosphere/contents/01006A800016E000/romfs/skyline/plugins/libssbusync.nro` | Cambia dentro de tu copia una dirección de servidor por la de Lanterna, para que el mod también funcione en Quickplay. Preterna lo hace sin preguntar cada vez que se abre. **Volver a Nintendo** lo deja como estaba. |
| Instalar Online Deluxe (opcional) | `atmosphere/contents/01006A800016E000/`, `ultimate/arcropolis/resources/` y `ultimate/ssbu_online_deluxe/config.toml` | Los archivos del mod. Quita también el overclock de su versión anterior (`libnx_over.nro` y el arranque de `00FF0000A11CE0FF`), como pide su autor. **Volver a Nintendo** no lo desinstala: hazlo en el menú del mod. |
| Overclock (opcional) | `atmosphere/contents/00FF0000636C6BFF/`, `atmosphere/contents/00FF0000BEEFB001/` y `libssbu_oc_bridge.nro` | Dos módulos que arrancan con la consola y suben las velocidades en las partidas de Smash. **Volver a Nintendo** no lo quita: apágalo en el menú del mod. |

- **No se descarga ni se reparte ningún archivo de Nintendo.**
  - El almacén de certificados se arma en tu consola, a partir de su propio CertStore
    (título de sistema `0100000000000800`).
  - Solo se le suma la CA de Lanterna. Está dentro de la app y es la parte pública; la clave
    privada nunca sale del PC de Sagaz.
- **La lista de servidores llega cifrada.** La app solo acepta la descarga si el servidor
  demuestra que su certificado lo firmó la CA de Lanterna.
- **El almacén de certificados vale para emuMMC y sysMMC**: Atmosphère usa la misma carpeta
  `atmosphere/contents` en los dos. Lo único que hace es confiar en una CA más. La lista de
  servidores, en cambio, solo cambia el modo en el que abriste la app.
- **Nada más se toca**: no cambia la identidad de la consola, y solo instala módulos si activas el
  overclock.
- **Se puede tener a la vez que el de Prelude u OpenPak**: los parches de certificados son
  idénticos. Preterna solo borra los suyos.

## Si algo falla

- **"No se completó" al descargar la lista**: la consola no tiene internet o el servidor está
  apagado. Mira cómo está en <https://57.156.67.83/estado>.
- **"Sin respuesta"**: lo mismo. El servidor no contestó a la consola.
- **"Revisar" (la consola no acepta el certificado de Lanterna)**: abre Preterna 1.4.0 o más
  nueva y reinicia cuando te lo pida. Si sigue igual, tu sistema no es uno de los de la tabla de
  arriba.
- **2810-1819 al vincular la cuenta**: el navegador de la consola no acepta el certificado. Abre
  Preterna 1.3.1 o más nueva y reinicia cuando te lo pida. Si sigue igual, tu sistema no es uno de
  los de la tabla de arriba.
- **"Ya hay un respaldo anterior"**: quedó un respaldo de una vez anterior en
  `switch/preterna/respaldo/`. Revisa qué hay, devuelve tus archivos a su sitio y borra la
  carpeta.
- **No abras otras apps que cambien la red de la consola** (hosts o certificados) con Lanterna
  activado: reescriben estos mismos archivos.
- **Si antes pusiste a mano una lista que manda nombres a Lanterna** (el kit de Sagaz, por
  ejemplo), no pasa nada. La app la reconoce, la reemplaza sin guardarla y "Volver" deja la
  consola en modo Nintendo.
- Para pedir ayuda, manda a Sagaz una foto de la pantalla de la app, el código de error del juego
  y la hora.

## Compilar

Con GitHub Actions activado en el repo, se compila en cada cambio con devkitPro
(`devkitpro/devkita64`) y se publica en la release `latest`. En local, con devkitPro y los
paquetes `switch-curl switch-zlib switch-sdl2 switch-sdl2_ttf`:

```
make
cc -std=c11 -Wall -Wextra -Werror -o test_certstore test/test_certstore.c source/certstore.c && ./test_certstore
cc -std=c11 -Wall -Wextra -Werror -o test_hosts test/test_hosts.c source/hosts.c && ./test_hosts
cc -std=c11 -Wall -Wextra -Werror -o test_update test/test_update.c source/update.c && ./test_update
cc -std=c11 -Wall -Wextra -Werror -o test_bandera test/test_bandera.c source/bandera.c && ./test_bandera
cc -std=c11 -Wall -Wextra -Werror -o test_navegador test/test_navegador.c && ./test_navegador
cc -std=c11 -Wall -Wextra -Werror -o test_certificados test/test_certificados.c && ./test_certificados
cc -std=c11 -Wall -Wextra -Werror -o test_deluxe test/test_deluxe.c && ./test_deluxe
cc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -o test_deluxe_mod test/test_deluxe_mod.c -lz && ./test_deluxe_mod
```

- `test_certstore` comprueba que el editor del almacén de certificados da, byte a byte, lo mismo
  que `build-certstore.py` de Lanterna, que ya funcionó en consola. Para eso usa almacenes
  sintéticos (`test/fixtures/`), no datos de Nintendo.
- `test_update` comprueba que solo se ofrece una versión más nueva y bien escrita.
- `test_bandera` comprueba que el parche de la bandera está bien formado para los 110 países.
- `test_navegador` y `test_certificados` comprueban que esos parches están bien formados.
- `test_deluxe_mod` instala, actualiza y quita el mod y su overclock en una SD inventada (la carpeta
  `sd`, que no debe existir antes).
- `test_hosts` comprueba que la línea que bloquea Nintendo va antes que la lista del servidor.
- La pantalla (`source/ui.c`) solo usa SDL2, así que también compila en un PC para revisarla. Dibuja
  60 veces por segundo; lo que tarda (descargas, archivos) corre en otro hilo (`work`, en `main.c`).
- Los dibujos (`data/*.rgba`, `icon.jpg`) salen de `tools/assets.py`, que usa Edge y Pillow.

## Créditos

- La app original, lanterna-switch, es de SagazArias. Esta versión es de SauljuasjuasXD: pantalla
  nueva, línea que bloquea Nintendo, comprobación de certificados y pregunta de reinicio.
- La idea del parche de banderas es de
  [alyeri/mk8d-country-flags](https://github.com/alyeri/mk8d-country-flags) (licencia MIT), para las
  versiones 3.0.5 y 4.0.0. El de la 4.0.1 se hizo para Preterna.
- Los puntos de los parches del navegador y de certificados son de
  [openpak/switch-patcher](https://github.com/openpak/switch-patcher) (licencia AGPL-3.0).
- SSBU Online Deluxe es de [saad-script](https://github.com/saad-script/ssbu-online-deluxe); usa piezas
  de WuBoytH, Raytwo, ultimate-research, HDR-Development, Coolsonickirby y project-ultelier. El módulo
  del overclock es de [Horizon OC](https://github.com/Horizon-OC/Horizon-OC). Preterna no incluye nada
  de eso: lo descarga de ahí cuando lo pides.
- Tipografía [Inter](https://github.com/rsms/inter), con licencia SIL Open Font License 1.1
  (`Inter-LICENSE.txt`).
