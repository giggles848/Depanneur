// Download counts and star ratings for Depanneur. Runs on Cloudflare Workers with a D1 database.
//
//   GET  /stats                          {"apps":{"id":[downloads, ratings, star total]}}
//   POST /install  app=ID&device=HEX     counts one download per Wii
//   POST /rate     app=ID&device=HEX&stars=1..5     one rating per Wii, sending again changes it
//
// "device" is a random number the shop makes up. Addresses are only used to limit how fast requests
// arrive and are not saved.

const ID = /^[A-Za-z0-9_-]{1,39}$/;
const DEVICE = /^[0-9a-f]{32}$/;

const reply = (body, status = 200) =>
  new Response(JSON.stringify(body), { status, headers: { "content-type": "application/json", "cache-control": "no-store" } });

async function stats(db) {
  const { results } = await db.prepare("SELECT app, downloads, votes, stars FROM totals").all();
  const apps = {};
  for (const r of results) apps[r.app] = [r.downloads, r.votes, r.stars];
  return reply({ apps });
}

// Each batch runs as one transaction, so the totals always match the rows behind them.
async function install(db, app, device) {
  await db.batch([
    db.prepare("INSERT INTO totals (app) VALUES (?1) ON CONFLICT DO NOTHING").bind(app),
    db.prepare("UPDATE totals SET downloads = downloads + NOT EXISTS (SELECT 1 FROM installs WHERE app = ?1 AND device = ?2) WHERE app = ?1").bind(app, device),
    db.prepare("INSERT OR IGNORE INTO installs (app, device) VALUES (?1, ?2)").bind(app, device),
  ]);
}

async function rate(db, app, device, stars) {
  await db.batch([
    db.prepare("INSERT INTO totals (app) VALUES (?1) ON CONFLICT DO NOTHING").bind(app),
    db.prepare(
      "UPDATE totals SET votes = votes + NOT EXISTS (SELECT 1 FROM ratings WHERE app = ?1 AND device = ?2), " +
      "stars = stars + ?3 - COALESCE((SELECT stars FROM ratings WHERE app = ?1 AND device = ?2), 0) WHERE app = ?1",
    ).bind(app, device, stars),
    db.prepare("INSERT INTO ratings (app, device, stars) VALUES (?1, ?2, ?3) ON CONFLICT (app, device) DO UPDATE SET stars = ?3").bind(app, device, stars),
  ]);
}

export default {
  async fetch(request, env) {
    const path = new URL(request.url).pathname;
    const who = request.headers.get("cf-connecting-ip") || "unknown";
    if (!(await env.LIMIT.limit({ key: who })).success) return reply({ error: "too fast" }, 429);

    if (request.method === "GET" && path === "/stats") return stats(env.DB);
    if (request.method !== "POST" || (path !== "/install" && path !== "/rate")) return reply({ error: "not found" }, 404);

    const text = await request.text();
    if (text.length > 200) return reply({ error: "too long" }, 413);
    const form = new URLSearchParams(text);
    const app = form.get("app") || "";
    const device = form.get("device") || "";
    if (!ID.test(app) || !DEVICE.test(device)) return reply({ error: "bad request" }, 400);

    if (path === "/install") {
      await install(env.DB, app, device);
    } else {
      const stars = Number(form.get("stars"));
      if (!Number.isInteger(stars) || stars < 1 || stars > 5) return reply({ error: "bad request" }, 400);
      await rate(env.DB, app, device, stars);
    }
    return reply({ ok: true });
  },
};
