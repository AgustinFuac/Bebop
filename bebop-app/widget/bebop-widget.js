// Widget de Bebop para la app Scriptable (tamaño pequeño o mediano).
// La primera vez, ejecútalo dentro de Scriptable para guardar la dirección y tu clave.
const leer = (k) => (Keychain.contains(k) ? Keychain.get(k) : null);

if (config.runsInApp && (!leer("bebop_url") || !leer("bebop_clave"))) {
  const a = new Alert();
  a.title = "Conectar con Bebop";
  a.addTextField("https://bebop.TU-CUENTA.workers.dev", leer("bebop_url") || "");
  a.addSecureTextField("Tu clave");
  a.addAction("Guardar");
  await a.present();
  Keychain.set("bebop_url", a.textFieldValue(0).trim().replace(/\/$/, ""));
  Keychain.set("bebop_clave", a.textFieldValue(1).trim());
}

const NOMBRES = { idle: "En reposo", printing: "Imprimiendo", paused: "En pausa", finished: "Terminada", error: "Error" };
const w = new ListWidget();
const fondo = new LinearGradient();
fondo.colors = [new Color("#12363D"), new Color("#081A1F")];
fondo.locations = [0, 1];
w.backgroundGradient = fondo;
w.refreshAfterDate = new Date(Date.now() + 5 * 60 * 1000); // iOS decide el momento real

function linea(texto, tamano, color = "#E9F6EF", negrita = false) {
  const t = w.addText(texto);
  t.textColor = new Color(color);
  t.font = negrita ? Font.boldSystemFont(tamano) : Font.systemFont(tamano);
  t.lineLimit = 1;
}

try {
  const r = new Request(leer("bebop_url") + "/api/estado");
  r.headers = { Authorization: "Bearer " + leer("bebop_clave") };
  r.timeoutInterval = 10;
  const d = await r.loadJSON();
  if (d.error) throw new Error(d.error);
  const p = d.impresora;
  const activa = p && (p.estado === "printing" || p.estado === "paused");
  linea("Bebop", 13, "#A3C4BE");
  w.addSpacer();
  if (activa) linea(p.porcentaje + " %", 36, "#E9F6EF", true);
  linea(p ? NOMBRES[p.estado] || p.estado : "Sin datos", 15, "#E9F6EF", true);
  if (activa) {
    const fin = new Date(Date.now() + p.minutos * 60000);
    const df = new DateFormatter();
    df.dateFormat = "HH:mm";
    linea("Termina ~" + df.string(fin), 13, "#A3C4BE");
  }
  w.addSpacer();
  const hora = new DateFormatter();
  hora.dateFormat = "HH:mm";
  linea((d.conectado ? "Visto " : "Sin conexión · ") + hora.string(new Date()), 11, "#A3C4BE");
  w.url = leer("bebop_url");
} catch (e) {
  linea("Bebop", 13, "#A3C4BE");
  linea("Sin conexión", 15, "#FF8080", true);
}

Script.setWidget(w);
if (config.runsInApp) await w.presentSmall();
Script.complete();
