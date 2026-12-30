# Bebop: droide de escritorio y visor de la Bambu Lab X1C

Registro del proyecto y plan. Última actualización: 30-12-2026.

## Objetivo
Un pequeño droide de escritorio con personalidad que vigila la impresora, muestra la hora y habla
con pitidos en un idioma propio. **La meta es entenderlo sin mirar el móvil**, y más adelante
hablarle con un micrófono en lugar de escribirle.

## Estado
| Fase | Contenido | Estado |
|---|---|---|
| 0 | Visor de la impresora | Hecha (noviembre 2026) |
| 0b | Reloj con bandada en standby | Hecha, 22-12-2026 |
| 1 | Voz por buzzer y página web | Hecha, 29-12-2026 |
| 2 | IA, personalidad y frases en pantalla | Hecha, 29-12-2026 |
| **3** | **Lenguaje** | **Siguiente** |
| 4 | Micrófono | Cuando haya micrófono |

## Qué se ha logrado
- **Visor**: progreso, tiempo, temperaturas, capa y avisos de la impresora por MQTT local (TLS).
  Botón: corto enciende o apaga la luz (sin probar en la impresora), largo pausa o reanuda.
- **Reloj en standby**: hora por internet sobre una bandada de 180 píxeles de colores. Entra tras
  1 minuto de reposo, o 10 segundos si la impresora no responde.
- **Voz**: 24 palabras, cada una con su melodía fija, y 7 emociones que cambian velocidad y tono.
- **Página web** `http://droide.local`: chat con Bebop y un botón por palabra.
- **IA**: Gemini 3.5 Flash Lite, con 3.1 Flash Lite de reserva. Capa gratuita: 15 peticiones por
  minuto y 500 al día por modelo. Recuerda los últimos 4 intercambios hasta que se apaga.
- **Personalidad**: cazarrecompensas espacial retirado. Tranquilo, humor seco, cordial. Se ajusta en
  `BRAIN_PROMPT` (`brain.h`), no en AI Studio.
- **Frases en pantalla**: al pedirle una cita o reflexión, los pájaros se reúnen a la izquierda, se
  vuelven polvo que escribe la frase y al final renacen por la derecha. Letra Georgia.

## Problemas encontrados y cómo se resolvieron
| Problema | Causa | Solución |
|---|---|---|
| En standby la pantalla se quedaba negra pero encendida | El panel se dormía, pero la luz sigue encendida | Mostrar el reloj en vez de apagarla |
| Riesgo de que el reloj se congelara con la impresora apagada (previsto, no llegó a pasar) | Cada reintento de MQTT bloquea `loop()` varios segundos | Reloj, web y voz van en tareas aparte |
| El buzzer estaba conectado a GPIO0 | GPIO0 es el botón | Moverlo a GPIO1 |
| Google rechazaba la clave | Faltaban las comillas en `config.h` | Añadidas |
| La memoria libre bajaba a 4,6 KB al hablar con la IA | Dos conexiones cifradas a la vez y reservas demasiado grandes | Búfer MQTT de 24 a 16 KB y pila web de 10 a 8 KB |
| Error 503 "mucha demanda" y respuestas lentas (hasta 17 s) | Saturación de la capa gratuita de Google | Modelo de reserva y aviso en la página. **Sigue pasando a ratos** |
| Metía datos de la impresora en todas las respuestas | Instrucciones poco claras | Solo si se le pregunta |
| Repetía "esperar" | Vocabulario corto | Prohibido usarla de relleno. **Mejora, pero aún sale**: se resuelve en la fase 3 |
| Apático y poco cordial | Personalidad demasiado dura | Suavizada: la ironía nunca va contra quien le habla |
| La animación iba a unos 9 fotogramas por segundo | Calculaba el color de cada pájaro en las 12 franjas de la pantalla | Descartar antes los que no caen en la franja: unos 12 por segundo |
| La placa arrancó dos veces tras una subida | Casi seguro, abrir el monitor serie: reinicia la placa por USB | El registro muestra el motivo de cada arranque (11 = USB) |
| Citas con autor dudoso | La IA a veces se lo inventa | **Pendiente**. Opción: lista fija de citas guardada en la placa |

## App del móvil (30-12-2026)
`remote.h` consulta cada 6 s el buzón de `bebop-app/` (certificado verificado) desde la tarea web, así
que no se solapa con Gemini. El chat remoto y el local usan `chatRun`; pedir la luz la manda `loop()`.
Luz probada desde la app (la impresora responde `success`). Memoria libre mínima con MQTT conectado:
15,5 KB (63 KB sin impresora). La impresora debe tener IP fija: reservarla en el router.

## IA a través de Cloudflare (30-12-2026)
La placa manda la petición de Gemini a `/api/pensar` por la conexión que ya tiene abierta con el buzón;
el Worker pone la clave (secreto `AI_KEY`). Si falla, la placa llama a Google como antes (por eso la
clave sigue en `config.h`). App: de 14-17 s a 1,5-8 s; droide.local: de 4-11 s a 1-2 s. Memoria libre
mínima: de 12 a 20-32 KB. Con Google saturado (503) todavía hay respuestas de 25-30 s.
Volver atrás: copias `bambu_display_v2_antes_nube_20261230` y `bebop-app_antes_nube_20261230`.

## Fase 3: Lenguaje
**30-12-2026: idioma con lógica en lugar de palabras sueltas** (programado, sin subir a la placa). La meta
es entenderlo de oído con el tiempo.
- 24 melodías: contrarios = la misma melodía al revés (las 5 parejas antiguas solo son parecidas),
  "pregunta" al final, repetir = "mucho", orden: cuándo, quién o qué, cómo, pregunta.
- Para ampliar: una línea por palabra en `VOICE_WORDS` (`voice.h`); la gramática está en `BRAIN_PROMPT`.
- Lo que dice se ve también al imprimir o con error, sobre la mitad inferior de la pantalla.
- Pendiente: la palabra que suena en pantalla, reacciones a la impresora, juego de oído y horas de silencio.

**Subido a la placa el 30-12-2026**, con dos cambios más:
- En el reloj, toque corto = luz, con aviso como un mensaje; toque largo = pantalla de la impresora.
- Las partículas iban lentas por la consulta a la app (cada 6 s). Ahora consulta cada 15 s, y cada 6 s
  durante 2 minutos tras un mensaje. La pantalla va a 40 MHz. Sin consulta: 9,6 → 12,9 fotogramas/s.

**Espera de la app (30-12-2026):** abrir la conexión cifrada con el buzón tarda unos 5 s y frenaba
la animación. Ahora queda abierta mientras hay impresora (consulta cada 3 s, unos 39 KB de RAM) y se
cierra antes de hablar con Gemini, que tarda entre 4 y 12 s (medido 5 veces). Sustituye lo de los 15 s.

Plan anterior:

Que se entienda a Bebop mirando y escuchando, sin el móvil. Orden propuesto:

1. **Subtítulos en pantalla** (programado el 29-12-2026, `subtitle.h`, sin probar en la placa: Arial de
   14 px, hasta 4 líneas, pasa de página y se borra solo; falta la palabra que suena y decidir qué hacer al
   imprimir): lo que dice aparece bajo el reloj, en una placa de cristal líquido,
   con las partículas pasando por debajo y deformándose en los bordes.
   - Cabe en RAM si se calcula al vuelo, como la bandada y las frases: sin guardar imágenes.
   - El hueco es de unas 2 líneas de 20 letras y las respuestas llegan a 20 palabras: hay que pasar
     el texto por partes, al ritmo de los pitidos.
   - Mostrar también la palabra del idioma que suena en cada momento, para aprenderla.
   - Durante una impresión, decidir dónde va sin tapar el progreso.
2. **Reacciones a la impresora**, sin gastar peticiones de IA: empieza, termina, se pausa, se cancela,
   error, se enciende o se apaga. Con frases propias variadas, pitidos y subtítulo.
   - No debe reaccionar al arrancar por un estado antiguo (por ejemplo, una impresión ya terminada).
3. **Ampliar el idioma**: palabras que hoy le faltan (filamento, hambre, dinero, amigo, trabajo,
   noche, música, descansar...) y reglas sencillas y constantes para combinarlas, como negar,
   preguntar o decir mucho y poco. No cambiar las 24 melodías actuales: ya se están aprendiendo.
4. **Repaso**: comprobar de oído qué palabras se reconocen y cuáles se confunden.

## Fase 4: Micrófono
- Micrófono I2S en GPIO5, 20 y 21, que están libres. Pulsar para hablar.
- La memoria es el límite: el audio tiene que enviarse por trozos y quizá haya que cerrar MQTT
  mientras se habla.

## Datos técnicos
**Conexiones (ESP32-C3 Super Mini)**: pantalla GC9A01 en SCK 4, MOSI 6, DC 3, CS 7 y RST 10. Sensor táctil HW-763 en
GPIO0 (VCC a 3V3, activo en alto). Buzzer MH-FMD pasivo en GPIO1, con VCC a 3V3. Se activa con nivel bajo, así que en
silencio el pin queda en alto.

**Compilar**: ESP32C3 Dev Module, partición Huge APP (3 MB), USB CDC On Boot activado.

**Memoria medida**: programa por encima del 60 % de 3 MB. RAM: unos 90 KB libres con MQTT conectado;
al hablar con la IA el mínimo visto desde el ajuste es 13 KB. **La RAM es el recurso escaso.**

**Pantalla**: unos 75 ms por fotograma, 46 de ellos de envío a 20 MHz. A 40 MHz iría más fluida sin
gastar RAM; se decidió dejarlo así.

**Archivos**
- `bambu_display_v2.ino`: impresora, botón, standby y arranque.
- `ui.h`, `round_display.h`: pantallas de impresión y controlador del panel.
- `clock.h`: reloj y bandada. `quote.h`: frases con polvo.
- `subtitle.h`: subtítulos bajo el reloj.
- `voice.h`: idioma. `droid.h`: buzzer y página web. `brain.h`: personalidad y Gemini.
- `config.h`: ajustes y **claves: no compartir este archivo**.
- `tools/gen_quote_font.ps1`: genera la letra de las frases.

**Privacidad**: cada mensaje envía a Google el texto, la hora, el estado de la impresora y el nombre
del trabajo. De la impresora, la IA solo puede encender y apagar la luz. Los mensajes de la app pasan por Cloudflare.

## Sin comprobar todavía
- Todo lo de Bebop durante una impresión real. El búfer MQTT de 16 KB solo se ha medido en reposo
  (mensaje más largo: 12,5 KB); si al imprimir la pantalla no se actualiza, mirar ahí primero.
- El encendido continuo durante días.
- En git desde el 30-12-2026: no hay copia de las versiones anteriores a los cambios de diciembre,
  salvo `bambu_display_v2.zip`, que es la versión de noviembre sin `config.h`.
