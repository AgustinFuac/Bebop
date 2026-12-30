# App de Bebop

Opcional: sirve para hablar con Bebop y ver la impresora fuera de casa.

- `public/`: la app web (chat y progreso).
- `src/worker.js` y `wrangler.toml`: el buzón en Cloudflare.
- `widget/bebop-widget.js`: el widget para Scriptable.

## Probado
Con el buzón ejecutándose en local y un Bebop simulado: claves, chat de ida y vuelta
y pantalla de la app en Chrome.

## Sin probar
iPhone real y widget (solo se revisó la sintaxis).

## Publicar
1. Crea una cuenta gratis de Cloudflare.
2. En esta carpeta: `npx wrangler login` y `npx wrangler deploy`.
3. Crea claves largas y distintas: `npx wrangler secret put CLAVE_BEBOP` para la placa y una
   por persona con su nombre, por ejemplo `CLAVE_ANA`.
4. En el iPhone abre la dirección en Safari, Compartir, "Añadir a pantalla de inicio",
   y escribe tu clave dentro de la app.
5. Widget: instala Scriptable, pega `bebop-widget.js`, ejecútalo una vez y añade el widget.
   Al tocarlo se abre Safari, no la app instalada.

La conversación es compartida: todas las personas con clave ven todos los mensajes.

La placa también usa `POST /api/pensar` (solo con su clave) para hablar con Gemini; necesita el
secreto `AI_KEY`.

## Lo que hará la placa (hecho: `bambu_display_v2/remote.h`)
Cada pocos segundos, `POST /api/bebop` con `Authorization: Bearer CLAVE_BEBOP`:

    {"impresora":{"estado":"printing","porcentaje":63,"minutos":84,"archivo":"x.3mf"},
     "respuesta":{"id":4,"texto":"..."}}

`estado`: idle, printing, paused, finished o error. `respuesta` solo va si hay algo que contestar.
La contestación es `{}` o un único mensaje:

    {"id":5,"de":"Ana","texto":"Apaga la luz"}

La luz se pide por el chat: la placa lo entiende, manda la orden a la impresora y contesta.
