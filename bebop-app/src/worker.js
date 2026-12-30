// Buzón de Bebop: la app deja mensajes, Bebop los recoge y contesta.
// También habla con Gemini en nombre de Bebop (/api/pensar).
// Secretos de Cloudflare: AI_KEY, CLAVE_BEBOP (la placa) y una CLAVE_NOMBRE por persona.
import { DurableObject } from "cloudflare:workers";

const CADUCA_CHAT = 120_000;
const CONECTADO = 30_000;
const MAX_TEXTO = 300;
const MAX_MENSAJES = 40;

const MODELOS = ["gemini-3.5-flash-lite", "gemini-3.1-flash-lite"];   // el segundo, de reserva

// Bebop manda la petición ya montada (personalidad, historial, estado); aquí solo se le pone la clave.
// Devuelve el JSON que escribió la IA. Si falla, Bebop llama a Google él mismo.
async function pensar(cuerpo, env) {
  let error = "";
  for (const [i, modelo] of MODELOS.entries()) {
    try {
      const r = await fetch(`https://generativelanguage.googleapis.com/v1beta/models/${modelo}:generateContent`, {
        method: "POST",
        headers: { "Content-Type": "application/json", "x-goog-api-key": env.AI_KEY },
        body: JSON.stringify(cuerpo),
        // El primero suele tardar 1 s; si se atasca, mejor pasar pronto al de reserva.
        signal: AbortSignal.timeout(i ? 8000 : 3500),   // Bebop espera 16 s como mucho
      });
      const d = await r.json();
      const texto = d.candidates?.[0]?.content?.parts?.[0]?.text;
      if (r.ok && texto) return new Response(texto, { headers: { "Cache-Control": "no-store" } });
      error = `${r.status} ${d.error?.message || "sin texto"}`;
    } catch (e) { error = e.name; }
    console.log("IA", modelo, error);
  }
  return json({ error }, 502);
}

const json = (obj, status = 200) =>
  Response.json(obj, { status, headers: { "Cache-Control": "no-store" } });

function quien(request, env) {
  const clave = (request.headers.get("Authorization") || "").replace(/^Bearer /, "");
  if (!clave) return null;
  if (clave === env.CLAVE_BEBOP) return "bebop";
  const secreto = Object.keys(env).find((k) => k.startsWith("CLAVE_") && env[k] === clave);
  return secreto ? secreto[6] + secreto.slice(7).toLowerCase() : null;   // CLAVE_ANA -> "Ana"
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (!url.pathname.startsWith("/api/")) return env.ASSETS.fetch(request);

    const usuario = quien(request, env);
    if (!usuario) return json({ error: "clave incorrecta" }, 401);
    const buzon = env.BUZON.get(env.BUZON.idFromName("casa"));

    let cuerpo = {};
    if (request.method === "POST") {
      try { cuerpo = await request.json(); } catch { return json({ error: "JSON no válido" }, 400); }
      if (!cuerpo || typeof cuerpo !== "object") return json({ error: "JSON no válido" }, 400);
    }

    const ruta = `${request.method} ${url.pathname}`;
    if (ruta === "POST /api/pensar" && usuario === "bebop") return pensar(cuerpo, env);
    if (ruta === "POST /api/bebop" && usuario === "bebop") return json(await buzon.bebop(cuerpo));
    if (ruta === "POST /api/bebop") return json({ error: "no permitido" }, 403);
    if (usuario === "bebop") return json({ error: "no permitido" }, 403);
    if (ruta === "GET /api/estado") return json(await buzon.estado(usuario));
    if (ruta === "POST /api/mensaje") {
      const texto = String(cuerpo.texto || "").trim().slice(0, MAX_TEXTO);
      if (!texto) return json({ error: "mensaje vacío" }, 400);
      return json(await buzon.pedir({ de: usuario, texto }));
    }
    return json({ error: "no existe" }, 404);
  },
};

export class Buzon extends DurableObject {
  // La última vez que Bebop llamó se guarda en memoria para no escribir en cada consulta.
  visto = 0;
  guardado = "";

  async mensajes() {
    const lista = (await this.ctx.storage.get("mensajes")) || [];
    const ahora = Date.now();
    for (const m of lista) {
      if ((m.fase === "pendiente" || m.fase === "enviado") && ahora - m.hora > CADUCA_CHAT) m.fase = "sin respuesta";
    }
    return lista;
  }

  async guardar(lista) {
    await this.ctx.storage.put("mensajes", lista.slice(-MAX_MENSAJES));
  }

  async pedir(pedido) {
    const lista = await this.mensajes();
    const id = (lista.at(-1)?.id || 0) + 1;
    lista.push({ id, ...pedido, hora: Date.now(), fase: "pendiente" });
    await this.guardar(lista);
    return { id };
  }

  async estado(yo) {
    const impresora = (await this.ctx.storage.get("impresora")) || null;
    const visto = this.visto || impresora?.hora || 0;
    return { yo, conectado: Date.now() - visto < CONECTADO, impresora, mensajes: await this.mensajes() };
  }

  // Bebop manda su estado y, si tiene, la respuesta anterior. Recibe como mucho UN pedido.
  async bebop({ impresora, respuesta }) {
    this.visto = Date.now();

    if (impresora && typeof impresora === "object") {
      const limpio = {
        estado: String(impresora.estado || "desconocido").slice(0, 20),
        porcentaje: Number(impresora.porcentaje) || 0,
        minutos: Number(impresora.minutos) || 0,
        archivo: String(impresora.archivo || "").slice(0, 80),
      };
      const firma = JSON.stringify(limpio);
      if (firma !== this.guardado) {
        this.guardado = firma;
        await this.ctx.storage.put("impresora", { ...limpio, hora: this.visto });
      }
    }

    const lista = await this.mensajes();
    let cambio = false;
    if (respuesta) {
      const m = lista.find((x) => x.id === respuesta.id && x.fase !== "listo");
      if (m) {
        m.fase = "listo";
        m.respuesta = String(respuesta.texto || "").slice(0, 600);
        cambio = true;
      }
    }
    const siguiente = lista.find((m) => m.fase === "pendiente");
    if (siguiente) { siguiente.fase = "enviado"; cambio = true; }
    if (cambio) await this.guardar(lista);

    if (!siguiente) return {};
    const { id, de, texto } = siguiente;
    return { id, de, texto };
  }
}
