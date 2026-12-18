(() => {
  "use strict";
  if (!/(^|\.)youtube(-nocookie)?\.com$/.test(location.hostname) || window.__antifyYT) return;
  window.__antifyYT = 1;

  /* 1. Take the ad schedule out of the video data, so no ad is ever queued. */
  const KEYS = ["adPlacements", "playerAds", "adSlots", "adBreakHeartbeatParams"];
  const strip = o => { if (o && typeof o === "object") for (const k of KEYS) if (k in o) delete o[k]; };
  const prune = o => {
    if (o && typeof o === "object") {
      strip(o); strip(o.playerResponse);
      if (Array.isArray(o)) for (const x of o) if (x) strip(x.playerResponse);
    }
    return o;
  };
  const parse = JSON.parse;
  JSON.parse = function () { return prune(parse.apply(this, arguments)); };
  const json = Response.prototype.json;
  Response.prototype.json = function () { return json.apply(this, arguments).then(prune); };
  let first;                                   /* the data baked into the watch page */
  Object.defineProperty(window, "ytInitialPlayerResponse", {
    configurable: true, enumerable: true, get: () => first, set: v => { first = prune(v); }
  });

  /* 2. Backup for an ad that still gets through: keep it off screen and silent,
        run it fast to its natural end, and press Skip when YouTube offers it. */
  /* It reacts to the player's own class changes instead of polling many times a second. */
  let before = null, player = null;
  const style = () => {
    const s = document.createElement("style");
    s.textContent = "#movie_player.ad-showing video{opacity:0!important}";
    document.head.appendChild(s);
  };
  const check = () => {
    const v = player.querySelector("video");
    if (!v) return;
    if (player.classList.contains("ad-showing")) {
      if (!before) before = { muted: v.muted, rate: v.playbackRate };
      v.muted = true;
      if (v.playbackRate !== 16) v.playbackRate = 16;
      const skip = player.querySelector(".ytp-skip-ad-button, .ytp-ad-skip-button, .ytp-ad-skip-button-modern");
      if (skip) skip.click();
    } else if (before) {
      v.muted = before.muted; v.playbackRate = before.rate; before = null;
    }
  };
  let styled = false;
  setInterval(() => {
    if (!styled && document.head) { style(); styled = true; }
    const p = document.getElementById("movie_player");
    if (p !== player) {
      player = p;
      if (p) new MutationObserver(check).observe(p, { attributes: true, attributeFilter: ["class"] });
    }
    if (player && (before || player.classList.contains("ad-showing"))) check();
  }, 500);
})();
