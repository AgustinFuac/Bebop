# Bebop

Un pequeño droide de escritorio que vigila una impresora Bambu Lab X1C, muestra la hora y habla con pitidos en un idioma propio. Lleva un ESP32-C3 Super Mini y una pantalla redonda de 1,28".

*Desk droid for a Bambu Lab X1C (ESP32-C3 + GC9A01). Code comments are in English, docs in Spanish.*

<img src="Docs/readme/07-chat.gif" width="320" alt="Bebop, una bola naranja con pantalla redonda, muestra la hora con partículas de colores y contesta con un subtítulo">

## Qué hace

- Muestra progreso, tiempo restante, temperaturas, capa y avisos de la impresora.
- En reposo, enseña la hora sobre una bandada de partículas.
- Conversa con IA (Gemini) y contesta con pitidos y subtítulos. Su idioma tiene 24 melodías.
- Enciende y apaga la luz de la impresora con un toque.
- Se le habla desde `http://droide.local` y, si quieres, desde una app web fuera de casa.

Es un proyecto personal, probado solo con una X1C. Lo que falta por probar está en el [informe](Informe%202-0.md).

## Cómo se hizo

| 1. En la protoboard | 2. Soldado, con supervisión | 3. Primer cuerpo impreso |
|---|---|---|
| <img src="Docs/readme/01-protoboard.jpg" width="230" alt="Pantalla redonda conectada con cables a una protoboard"> | <img src="Docs/readme/02-soldado.jpg" width="230" alt="Pantalla sobre una placa perforada mostrando una impresión, con el hocico de un gato encima"> | <img src="Docs/readme/03-cuerpo.jpg" width="230" alt="Pantalla dentro de media carcasa naranja, junto a un pulsador y dos tornillos"> |

| 4. En el escritorio | 5. Frases con polvo | 6. Con sensor táctil |
|---|---|---|
| <img src="Docs/readme/04-visita.jpg" width="230" alt="Un gato blanco en primer plano y Bebop detrás"> | <img src="Docs/readme/05-frases.gif" width="230" alt="Las partículas borran la hora y escriben una frase"> | <img src="Docs/readme/06-tactil.jpg" width="230" alt="Bebop abierto, con el sensor táctil rojo y una impresión al 25 %"> |

7. Y conversando, como en la imagen del principio: responde con pitidos y subtítulos.

## Material y conexiones

| Pieza | Pin de la pieza | ESP32-C3 |
|---|---|---|
| Pantalla GC9A01, 240×240, SPI | SCL | GPIO 4 |
| | SDA | GPIO 6 |
| | DC | GPIO 3 |
| | CS | GPIO 7 |
| | RST | GPIO 10 |
| Sensor táctil HW-763 (TTP223) | I/O | GPIO 0 |
| Buzzer pasivo MH-FMD, activo en bajo | I/O | GPIO 1 |

Las tres piezas se alimentan a 3V3 y GND.

## Instalación

1. Descarga el proyecto (**Code > Download ZIP**) y abre `bambu_display_v2/bambu_display_v2.ino` con Arduino IDE 2.
2. Instala el core **esp32 de Espressif** y las librerías **PubSubClient** y **ArduinoJson 7**.
3. En la carpeta `bambu_display_v2`, copia `config.example.h` como `config.h` y rellena:
   - `WIFI_SSID` y `WIFI_PASS`: tu WiFi.
   - `PRINTER_IP`, `PRINTER_SN` y `ACCESS_CODE`: los datos de tu impresora. El código de acceso sale en su pantalla, en los ajustes de red.
   - `AI_KEY`: una clave de Gemini, de [Google AI Studio](https://aistudio.google.com/apikey). Sin ella funciona todo menos la conversación.
4. En **Herramientas**, elige la placa **ESP32C3 Dev Module**, *USB CDC On Boot* en **Enabled** y *Partition Scheme* en **Huge APP**.
5. Sube el programa.

Reserva la IP de la impresora en tu router: si cambia, Bebop deja de encontrarla.

## Uso

| Pantalla | Toque corto | Toque de 1 segundo |
|---|---|---|
| Reloj | Luz de la impresora | Ver la impresora |
| Impresora | Luz de la impresora | Pausar o reanudar |

La luz funciona sin el modo desarrollador de la impresora. Pausar y reanudar no se ha probado y puede necesitarlo.

## App web (opcional)

Está en `bebop-app/` y usa una cuenta gratuita de Cloudflare. Los pasos están en su [LEEME](bebop-app/LEEME.md). Después, rellena `REMOTE_URL`, `REMOTE_KEY` y `THINK_URL` en `config.h`.

## Seguridad y privacidad

- `config.h` y `claves.txt` contienen tus claves. Están en `.gitignore`: no los compartas.
- `droide.local` no pide contraseña: cualquiera en tu WiFi puede hablar con Bebop.
- Cada mensaje envía a Google el texto, la hora, el estado de la impresora y el nombre del trabajo.

## Carpetas

- `bambu_display_v2/`: el programa actual. Su [PLAN.md](bambu_display_v2/PLAN.md) explica el diseño y los problemas resueltos.
- `bebop-app/`: app web, servidor de Cloudflare y widget de Scriptable.
- `bambu_display/`: primera versión, de noviembre de 2026.
- `test_gc9a01/`, `test_pantalla/`: pruebas de pantalla.
- `Res/`: diseños.
- `Docs/readme/`: fotos y animaciones de esta página.

## Créditos

Secuencia de arranque de la pantalla: [Adafruit GC9A01A](https://github.com/adafruit/Adafruit_GC9A01A). Letras: Liberation Sans, Georgia y Arial. Proyecto no oficial, sin relación con Bambu Lab.

## Licencia y mejoras

Licencia [MIT](LICENSE): puedes usarlo, cambiarlo y compartirlo, conservando el aviso de autoría. Las tipografías pertenecen a sus autores y no entran en esta licencia.

¿Se te ocurre algo mejor? Abre un *issue* con tu idea o un *pull request* con el cambio. No incluyas tu `config.h`.
