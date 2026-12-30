# Bebop: informe del proyecto

30 de diciembre de 2026. Continúa el `Informe 1-0.md` (12 de noviembre).

Bebop empezó como una pantalla para vigilar la impresora y hoy es un droide de escritorio que habla su propio idioma, conversa con IA y se puede consultar desde una app web. Funciona en la placa y tiene cuerpo impreso. Falta probar la app en el iPhone y seguir con el idioma.

## Logros

| Parte | Qué hace hoy |
|---|---|
| Visor de la impresora | Progreso, tiempo, temperaturas, capa y avisos de la Bambu Lab X1C en una pantalla redonda |
| Reloj | En reposo muestra la hora sobre una bandada de 180 partículas de colores |
| Idioma | 24 melodías con lógica: los contrarios suenan al revés (5 parejas antiguas solo se parecen) y las palabras se combinan |
| Personalidad | Cazarrecompensas espacial retirado, tranquilo y de humor seco, con 7 emociones; usa Gemini |
| Texto en pantalla | Subtítulos en Arial sobre una caja de cristal, también al imprimir, y frases que se escriben con polvo |
| Control por toque | Sensor HW-763: un toque cambia la luz de la impresora, probado |
| Chat en casa | Página `http://droide.local` |
| App web | Chat y progreso fuera de casa, a través de Cloudflare, con la paleta "Lima y petróleo" |
| Cuerpo | Impreso |

## Mejoras medidas

| Medida | Antes | Ahora |
|---|---|---|
| Respuesta en la app | 14-17 s | 1,5-8 s |
| Respuesta en droide.local | 4-11 s | 1-2 s casi siempre |
| Memoria libre mínima | 12 KB | 20-32 KB |
| Animación del reloj | unos 10 fotogramas/s | unos 13 fotogramas/s |

Las respuestas mejoraron al pasar Gemini por Cloudflare. Con Google saturado aún se tarda: en 3 pruebas fueron 25-30 s.

## Errores y cómo se resolvieron

### Pantalla y montaje

| Problema | Causa | Solución |
|---|---|---|
| Pantalla negra con la librería LovyanGFX (noviembre) | No se averiguó | Controlador propio; la librería solo dibuja en memoria |
| En reposo, pantalla negra pero iluminada | El panel se dormía, pero la luz trasera no se puede apagar | Mostrar el reloj |
| Sin imagen al montar el sensor táctil | No consta; la placa estaba bien | Resuelto durante el montaje |
| El buzzer estaba en el pin del botón | Los dos usaban GPIO0 | Buzzer a GPIO1 |
| Partículas lentas, primera vez | Se calculaba cada partícula en las 12 franjas de la pantalla | Descartar antes las que no caen en la franja |
| Partículas lentas, segunda vez | Abrir la conexión con la app tardaba unos 5 s y frenaba la animación | Dejar la conexión abierta y subir la pantalla a 40 MHz |

### IA y conexión

| Problema | Causa | Solución |
|---|---|---|
| Google rechazaba la clave | Faltaban las comillas en `config.h` | Añadirlas |
| La memoria libre bajaba a 4,6 KB | Dos conexiones cifradas a la vez y reservas grandes | Reservas más pequeñas y, después, Gemini por Cloudflare |
| Respuestas lentas y error 503 | Saturación de la capa gratuita de Google | Modelo de reserva y paso por Cloudflare. **Sigue pasando a ratos** |
| Hablaba siempre de la impresora | Instrucciones poco claras | Solo si se le pregunta |
| Apático y poco cordial | Personalidad demasiado dura | Suavizada |
| Repetía "esperar" | Vocabulario corto | Idioma nuevo con más combinaciones |
| La IP de la impresora cambió | La asigna el router | Actualizada. **No consta que esté reservada en el router** |

## Decisiones

- Pausar y detener se hace desde Bambu Handy, para no activar el modo desarrollador. La luz funciona sin él.
- La app no tiene botón de luz: se pide por el chat.
- La clave de Gemini sigue también en la placa, como reserva si falla Cloudflare.

## Sin probar

- La app en el iPhone y el widget de Scriptable. No consta ninguna prueba.
- El encendido continuo durante días.
- Una impresión real completa con todo lo nuevo. Si la pantalla no se actualiza, lo primero es mirar el búfer MQTT de 16 KB.

## Pendiente

1. Reservar la IP de la impresora en el router, si no está hecho.
2. Mostrar en pantalla la palabra que suena.
3. Reacciones propias cuando la impresora empieza, termina o falla.
4. Juego de oído para aprender el idioma.
5. Horas de silencio.
6. Evitar citas con autor inventado, por ejemplo con una lista fija.
7. Valorar Groq como reserva cuando Google esté saturado.
8. Micrófono, más adelante.

## El repositorio

No incluye `config.h`, `claves.txt` ni las copias de seguridad. Para compilar tras descargarlo, copia `config.example.h` como `config.h` en la misma carpeta y rellena tus datos. Los detalles técnicos están en `bambu_display_v2/PLAN.md`.
