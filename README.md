# Preterna

Un homebrew de Switch para cambiar la consola de **modo Nintendo** a **modo Lanterna**, y volver, con un botón.
Así ya no hace falta que nadie te pase archivos para la SD.

- **Modo Lanterna**: la consola se conecta al servidor de pruebas Lanterna para jugar en línea
  Super Smash Bros. Ultimate y Mario Kart 8 Deluxe con los amigos de Sagaz, en Switch o en
  [Citron Lanterna](https://github.com/SagazArias/citron-lanterna).
- **Modo Nintendo**: todo queda como estaba antes de activar Lanterna.

## Antes de empezar

- Una Switch con **Atmosphère** (mejor en emuMMC).
- **Tu cuenta de Lanterna.** Créala en <https://57.156.67.83/> con el código de invitación que
  te pasa Sagaz.
  - Hazlo **desde la misma red** (el mismo wifi) en la que está la Switch: el servidor solo
    atiende las IP autorizadas, y al crear la cuenta se autoriza la tuya.
  - Si tu IP cambia (al reiniciar el router, por ejemplo), entra en la misma página y usa
    "Ya tengo cuenta: autorizar mi IP".
- Los juegos en la misma versión que los de los demás: **SSBU 13.0.5** y **MK8D 4.0.1**.

## Activar el modo Lanterna

1. Descarga `preterna.nro` de [Releases](../../releases/tag/latest) y cópialo en la carpeta
   `switch/` de la SD.
2. En la consola, abre el menú de homebrew (el Álbum) y entra en **Preterna**.
3. Pulsa **A (Activar modo Lanterna)**. La app:
   1. descarga la lista de servidores de Lanterna;
   2. prepara el almacén de certificados **con los de tu propia consola** y le añade la CA de
      Lanterna;
   3. guarda lo que tenías en `switch/preterna/respaldo/`;
   4. escribe los archivos nuevos.
4. **Reinicia la consola.** Atmosphère solo lee estos archivos al arrancar.
5. Vincula tu cuenta de Lanterna:
   1. Ajustes del sistema → Usuarios → **Añadir usuario** → **Importar datos de usuario desde
      otra consola**.
   2. Responde: **no tengo** la consola donde está el usuario → la cuenta **sí** estaba vinculada
      → **Vincular cuenta Nintendo**.
   3. Sale el formulario del servidor, en francés. En "E-mail ou pseudo" pon tu usuario o tu
      correo de Lanterna y en "Mot de passe" tu contraseña.
   4. Usa ese usuario nuevo para jugar.
6. Abre el juego y entra en línea: en SSBU, **En línea → Arenas**; en MK8D, **Juego en línea**.

Si la lista de servidores cambia, vuelve a abrir la app y pulsa **A (Actualizar la lista de
servidores)**, y reinicia.

## Volver al modo Nintendo

1. Abre **Preterna** y pulsa **Y (Volver a modo Nintendo)**.
   - La app borra sus archivos y devuelve los tuyos desde `switch/preterna/respaldo/`.
2. **Reinicia la consola.**

Si algo no se pudo restaurar, la app lo dice y deja tu respaldo en `switch/preterna/respaldo/`.

## Qué cambia exactamente

Solo dos cosas de la SD, y las dos las lee Atmosphère al arrancar.

| Qué | Dónde | Para qué |
| --- | --- | --- |
| Lista de servidores | `atmosphere/hosts/emummc.txt` (o `sysmmc.txt` si arrancas en sysMMC) | Manda los nombres de los servidores de Nintendo al servidor de Lanterna. |
| Almacén de certificados | `atmosphere/contents/0100000000000800/romfs/` | Hace que la consola confíe en la CA de Lanterna, **sin desactivar la verificación de certificados**. |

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
- **Nada más se toca**: ni parches, ni sysmodules, ni la identidad de la consola.

## Si algo falla

- **"FALLO" al descargar la lista**: la consola no tiene internet o tu IP no está autorizada. Entra en
  <https://57.156.67.83/> **desde la misma red** y usa "Ya tengo cuenta: autorizar mi IP".
- **"Ya hay un respaldo anterior"**: quedó un respaldo de una vez anterior en
  `switch/preterna/respaldo/`. Revisa qué hay, devuelve tus archivos a su sitio y borra la
  carpeta.
- **No abras otras apps que cambien la red de la consola** (hosts o certificados) con Lanterna
  activado: reescriben estos mismos archivos.
- **Si antes pusiste los archivos de Lanterna a mano** (el kit de Sagaz), no pasa nada. La app los
  reconoce, los reemplaza sin guardarlos y "Volver" deja la consola en modo Nintendo.
- Para pedir ayuda, manda a Sagaz una foto de la pantalla de la app, el código de error del juego
  y la hora.

## Compilar

GitHub Actions lo compila en cada cambio con devkitPro (`devkitpro/devkita64`) y lo publica en la
release `latest`. En local, con devkitPro instalado:

```
make
cc -std=c11 -Wall -Wextra -Werror -o test_certstore test/test_certstore.c source/certstore.c && ./test_certstore
```

El test comprueba que el editor del almacén de certificados da, byte a byte, lo mismo que
`build-certstore.py` de Lanterna, que ya funcionó en consola. Para eso usa almacenes sintéticos
(`test/fixtures/`), no datos de Nintendo.
