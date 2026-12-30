const $ = (id) => document.getElementById(id);
const NOMBRES = { idle: "En reposo", printing: "Imprimiendo", paused: "En pausa", finished: "Terminada", error: "Error" };
let clave = localStorage.getItem("clave");
let ultimo = null;
let firmaChat = "";
let reloj;

async function api(ruta, cuerpo) {
  const r = await fetch("/api/" + ruta, {
    method: cuerpo ? "POST" : "GET",
    headers: { Authorization: "Bearer " + clave },
    body: cuerpo ? JSON.stringify(cuerpo) : undefined,
  });
  if (r.status === 401) { salir("Clave incorrecta"); throw new Error("401"); }
  if (!r.ok) throw new Error(r.status);
  return r.json();
}

function salir(mensaje) {
  clave = null;
  localStorage.removeItem("clave");
  clearTimeout(reloj);
  $("app").hidden = true;
  $("entrar").hidden = false;
  $("error").textContent = mensaje || "";
}

function duracion(min) {
  return min >= 60 ? `${Math.floor(min / 60)} h ${min % 60} min` : `${min} min`;
}

function burbuja(clase, texto, autor) {
  const li = document.createElement("li");
  li.className = clase;
  if (autor) {
    const s = document.createElement("small");
    s.textContent = autor;
    li.append(s);
  }
  li.append(texto);
  return li;
}

function pintar(d) {
  ultimo = d;
  const p = d.impresora;
  $("conexion").textContent = d.conectado ? "Conectado" : "Sin conexión";
  $("conexion").className = d.conectado ? "si" : "no";
  $("estado").textContent = p ? NOMBRES[p.estado] || p.estado : "Sin datos";
  const activa = p && (p.estado === "printing" || p.estado === "paused");
  $("porcentaje").textContent = activa ? p.porcentaje + " %" : "";
  $("relleno").style.width = (activa ? Math.min(100, Math.max(0, p.porcentaje)) : 0) + "%";
  $("archivo").textContent = p?.archivo || "";
  $("falta").textContent = activa ? "Faltan " + duracion(p.minutos) : "";

  const chat = d.mensajes;
  const firma = JSON.stringify(chat);
  if (firma === firmaChat) return;
  firmaChat = firma;
  $("chat").replaceChildren(...chat.flatMap((m) => {
    const mio = m.de === d.yo;
    const items = [burbuja(mio ? "yo" : "otro", m.texto, mio ? "" : m.de)];
    if (m.fase === "listo") items.push(burbuja("bebop", m.respuesta));
    else items.push(burbuja("bebop espera", m.fase === "sin respuesta" ? "No he podido contestar. Prueba otra vez." : "…"));
    return items;
  }));
  $("chat").scrollTop = $("chat").scrollHeight;
}

async function actualizar() {
  clearTimeout(reloj);
  if (!clave) return;
  try {
    pintar(await api("estado"));
    $("entrar").hidden = true;
    $("app").hidden = false;
    $("chat").scrollTop = $("chat").scrollHeight;
  } catch {
    if (!clave) return;
    $("conexion").textContent = "Sin internet";
    $("conexion").className = "no";
    $("app").hidden = false;
    $("entrar").hidden = true;
  }
  const esperando = ultimo?.mensajes.some((m) => m.fase === "pendiente" || m.fase === "enviado");
  if (!document.hidden) reloj = setTimeout(actualizar, esperando ? 1500 : 5000);
}

$("entrar").addEventListener("submit", (e) => {
  e.preventDefault();
  clave = $("clave").value.trim();
  localStorage.setItem("clave", clave);
  actualizar();
});

$("escribir").addEventListener("submit", async (e) => {
  e.preventDefault();
  const texto = $("texto").value.trim();
  if (!texto) return;
  $("texto").value = "";
  try { await api("mensaje", { texto }); } catch { $("texto").value = texto; }
  actualizar();
});

document.addEventListener("visibilitychange", () => { if (!document.hidden) actualizar(); });
if (clave) actualizar(); else $("entrar").hidden = false;
