(() => {
  "use strict";

  const key = decodeURIComponent(location.hash.slice(1));
  const $ = (id) => document.getElementById(id);

  if (!key) {
    showFatal("В ссылке нет кода доступа. Скопируйте ссылку или QR-код из настроек YaMusic.");
    return;
  }

  const state = {
    player: null,
    queue: { revision: null, total: 0, current: -1, offset: 0, editable: true, entries: [] },
    queueLoading: false,
    queueReloadPending: false,
    lastPlayerAt: 0,
    seeking: false,
    stopped: false,
    sseAbort: null,
    sseRetry: 0,
    reconnectTimer: null,
    searchTimer: null,
    searchSeq: 0,
    coverUrls: new Map(),
    coverPromises: new Map(),
  };

  function authHeaders(extra) {
    return Object.assign({ Authorization: "Bearer " + key }, extra || {});
  }

  function showFatal(message) {
    $("app").hidden = true;
    $("fatal").hidden = false;
    $("fatal-text").textContent = message;
  }

  function stopEverything() {
    state.stopped = true;
    if (state.sseAbort) {
      state.sseAbort.abort();
      state.sseAbort = null;
    }
    if (state.reconnectTimer !== null) {
      clearTimeout(state.reconnectTimer);
      state.reconnectTimer = null;
    }
    if (state.searchTimer !== null) {
      clearTimeout(state.searchTimer);
      state.searchTimer = null;
    }
  }

  class ApiError extends Error {
    constructor(status, code, data) {
      super(code || "HTTP " + status);
      this.status = status;
      this.code = code;
      this.data = data;
    }
  }

  async function api(path, options = {}) {
    const init = {
      method: options.method || "GET",
      headers: authHeaders(options.body !== undefined ? { "Content-Type": "application/json" } : null),
      cache: "no-store",
      credentials: "omit",
    };
    if (options.body !== undefined) init.body = JSON.stringify(options.body);
    if (options.signal) init.signal = options.signal;

    let response;
    try {
      response = await fetch(path, init);
    } catch (error) {
      if (options.signal && options.signal.aborted) throw error;
      throw new ApiError(0, "network", null);
    }

    if (response.status === 401) {
      stopEverything();
      showFatal("Ссылка устарела. Откройте новую ссылку или QR-код из настроек YaMusic.");
      throw new ApiError(401, "key", null);
    }

    if (response.status === 204) return null;

    let data = null;
    try {
      data = await response.json();
    } catch (_) {
      data = null;
    }
    if (!response.ok) {
      const code = data && typeof data.error === "string" ? data.error : "http";
      throw new ApiError(response.status, code, data);
    }
    return data;
  }

  let toastTimer = null;
  function toast(message) {
    const element = $("toast");
    element.textContent = message;
    element.hidden = false;
    if (toastTimer !== null) clearTimeout(toastTimer);
    toastTimer = setTimeout(() => {
      element.hidden = true;
      toastTimer = null;
    }, 2600);
  }

  function formatTime(ms) {
    const total = Math.max(0, Math.floor((Number(ms) || 0) / 1000));
    const hours = Math.floor(total / 3600);
    const minutes = Math.floor((total % 3600) / 60);
    const seconds = total % 60;
    const pad = (value) => String(value).padStart(2, "0");
    if (hours > 0) return hours + ":" + pad(minutes) + ":" + pad(seconds);
    return minutes + ":" + pad(seconds);
  }

  function artistNames(track) {
    if (!track || !Array.isArray(track.artists)) return "";
    return track.artists.map((artist) => artist && artist.name ? artist.name : "").filter(Boolean).join(", ");
  }

  function coverUrl(handle) {
    if (!handle) return Promise.resolve(null);
    if (state.coverUrls.has(handle)) return Promise.resolve(state.coverUrls.get(handle));
    if (state.coverPromises.has(handle)) return state.coverPromises.get(handle);

    const promise = fetch("/api/cover/" + encodeURIComponent(handle), {
      headers: authHeaders(),
      cache: "no-store",
      credentials: "omit",
    })
      .then(async (response) => {
        if (response.status === 401) {
          stopEverything();
          showFatal("Ссылка устарела. Откройте новую ссылку или QR-код из настроек YaMusic.");
          return null;
        }
        if (!response.ok) return null;
        const blob = await response.blob();
        if (!blob.type.startsWith("image/")) return null;
        const url = URL.createObjectURL(blob);
        state.coverUrls.set(handle, url);
        return url;
      })
      .catch(() => null)
      .finally(() => {
        state.coverPromises.delete(handle);
      });

    state.coverPromises.set(handle, promise);
    return promise;
  }

  function setCoverImage(imageElement, handle, emptyElement) {
    const token = handle || "";
    imageElement.dataset.coverHandle = token;
    if (!handle) {
      imageElement.hidden = true;
      imageElement.removeAttribute("src");
      if (emptyElement) emptyElement.hidden = false;
      return;
    }
    if (emptyElement) emptyElement.hidden = true;
    coverUrl(handle).then((url) => {
      if (imageElement.dataset.coverHandle !== token) return;
      if (!url) {
        imageElement.hidden = true;
        if (emptyElement) emptyElement.hidden = false;
        return;
      }
      imageElement.src = url;
      imageElement.hidden = false;
    });
  }

  function setConnection(kind, text) {
    const element = $("connection");
    element.textContent = text;
    element.classList.toggle("pill-on", kind === "on");
    element.classList.toggle("pill-off", kind !== "on");
  }

  function renderPlayer() {
    const player = state.player;
    if (!player) return;

    const track = player.track || null;
    $("track-title").textContent = track ? track.title : "Ничего не играет";
    $("track-artists").textContent = track ? artistNames(track) : "";
    $("track-album").textContent = track && track.album && track.album.title ? track.album.title : "";

    setCoverImage($("cover"), track && track.cover ? track.cover : "", $("cover-empty"));

    const playButton = $("play");
    if (player.loading) {
      playButton.textContent = "Загрузка…";
    } else if (player.playing) {
      playButton.textContent = "Пауза";
    } else {
      playButton.textContent = "Играть";
    }

    const shuffle = $("shuffle");
    shuffle.classList.toggle("active", Boolean(player.shuffle));
    shuffle.textContent = player.shuffle ? "Перемешивание: вкл" : "Перемешивание: выкл";

    const repeat = $("repeat");
    const repeatLabels = { off: "Повтор: выкл", all: "Повтор: всё", one: "Повтор: трек" };
    repeat.textContent = repeatLabels[player.repeat] || repeatLabels.off;
    repeat.classList.toggle("active", player.repeat !== "off");

    const volume = $("volume");
    if (document.activeElement !== volume) {
      volume.value = String(Math.max(0, Math.min(100, Number(player.volume) || 0)));
    }

    $("seek").max = String(Math.max(1, Math.round(Number(player.durationMs) || 0)));
    updateProgress();
  }

  function updateProgress() {
    const player = state.player;
    if (!player) return;
    const duration = Math.max(0, Number(player.durationMs) || 0);
    let position = Math.max(0, Number(player.positionMs) || 0);
    if (player.playing && !player.loading) {
      position += Math.max(0, performance.now() - state.lastPlayerAt);
    }
    if (duration > 0) position = Math.min(position, duration);

    const seek = $("seek");
    if (!state.seeking) {
      seek.max = String(Math.max(1, Math.round(duration)));
      seek.value = String(Math.round(position));
    }
    $("position").textContent = formatTime(state.seeking ? Number(seek.value) : position);
    $("duration").textContent = formatTime(duration);
  }

  function renderQueue() {
    const queue = state.queue;
    const list = $("queue-list");
    const total = $("queue-total");
    const mode = $("queue-mode");

    const shown = Array.isArray(queue.entries) ? queue.entries.length : 0;
    let totalText = "Всего: " + (Number(queue.total) || 0);
    if (shown < (Number(queue.total) || 0)) {
      totalText += " · показаны первые " + shown;
    }
    total.textContent = totalText;
    mode.hidden = Boolean(queue.editable);

    list.replaceChildren();
    for (let index = 0; index < shown; ++index) {
      const entry = queue.entries[index];
      const track = entry.track || {};
      const isCurrent = index === queue.current;
      const item = document.createElement("li");
      item.className = "queue-item" + (isCurrent ? " current" : "");

      const main = document.createElement("button");
      main.type = "button";
      main.className = "queue-main";
      main.setAttribute("aria-label", "Играть: " + (track.title || "трек"));

      const image = document.createElement("img");
      image.className = "queue-cover";
      image.alt = "";
      image.hidden = true;
      if (track.cover) setCoverImage(image, track.cover, null);

      const info = document.createElement("div");
      info.className = "queue-info";
      const title = document.createElement("div");
      title.className = "queue-title";
      title.textContent = track.title || "Без названия";
      const meta = document.createElement("div");
      meta.className = "queue-meta";
      const names = artistNames(track);
      meta.textContent = names || (track.album && track.album.title ? track.album.title : "");
      info.append(title, meta);
      main.append(image, info);

      main.addEventListener("click", () => {
        if (isCurrent) return;
        if (queue.editable && entry.uid) {
          sendAction("/api/queue/play", { uid: entry.uid }, () => loadQueue());
        } else {
          sendAction("/api/queue/play", { index: index }, () => loadQueue());
        }
      });

      item.append(main);

      if (queue.editable && !entry.fixed && entry.uid) {
        const actions = document.createElement("div");
        actions.className = "queue-actions";

        const up = document.createElement("button");
        up.type = "button";
        up.className = "btn small";
        up.textContent = "Выше";
        up.disabled = index === 0;
        up.addEventListener("click", () => {
          if (index === 0) return;
          const before = queue.entries[index - 1].uid;
          sendAction(
            "/api/queue/move",
            { uid: entry.uid, before: before, revision: queue.revision },
            () => loadQueue()
          );
        });

        const down = document.createElement("button");
        down.type = "button";
        down.className = "btn small";
        down.textContent = "Ниже";
        down.disabled = index >= shown - 1;
        down.addEventListener("click", () => {
          if (index >= shown - 1) return;
          const beforeEntry = index + 2 < shown ? queue.entries[index + 2] : null;
          const before = beforeEntry && beforeEntry.uid ? beforeEntry.uid : 0;
          sendAction(
            "/api/queue/move",
            { uid: entry.uid, before: before, revision: queue.revision },
            () => loadQueue()
          );
        });

        const remove = document.createElement("button");
        remove.type = "button";
        remove.className = "btn small";
        remove.textContent = "Убрать";
        remove.addEventListener("click", () => {
          sendAction(
            "/api/queue/remove",
            { uid: entry.uid, revision: queue.revision },
            () => loadQueue()
          );
        });

        actions.append(up, down, remove);
        item.append(actions);
      }

      list.append(item);
    }

    const status = $("queue-status");
    if (shown === 0) {
      status.textContent = "Очередь пуста";
      status.hidden = false;
    } else {
      status.hidden = true;
    }
  }

  async function loadQueue() {
    if (state.stopped) return;
    if (state.queueLoading) {
      state.queueReloadPending = true;
      return;
    }
    state.queueLoading = true;
    try {
      const data = await api("/api/queue?offset=0&limit=200");
      if (data && Array.isArray(data.entries)) {
        state.queue = data;
        renderQueue();
      }
    } catch (error) {
      if (error && error.status !== 401) {
        $("queue-status").textContent = "Не удалось загрузить очередь";
        $("queue-status").hidden = false;
      }
    } finally {
      state.queueLoading = false;
      if (state.queueReloadPending && !state.stopped) {
        state.queueReloadPending = false;
        loadQueue();
      }
    }
  }

  async function sendAction(path, body, onConflict) {
    try {
      if (body === undefined) {
        await api(path, { method: "POST" });
      } else {
        await api(path, { method: "POST", body: body });
      }
      return true;
    } catch (error) {
      if (!error || error.status === 401) return false;
      if (error.status === 409) {
        toast("Очередь изменилась — обновляю");
        if (typeof onConflict === "function") onConflict();
        else loadQueue();
        return false;
      }
      if (error.status === 410) {
        toast("Результат устарел — обновите поиск");
        return false;
      }
      if (error.status === 429) {
        toast("Слишком часто — попробуйте чуть позже");
        return false;
      }
      toast("Не получилось выполнить действие");
      return false;
    }
  }

  function addTrack(handle, where) {
    const messages = {
      now: "Включаю трек",
      next: "Добавлено следующим",
      end: "Добавлено в очередь",
    };
    sendAction("/api/queue/add", { track: handle, where: where }, () => loadQueue())
      .then((ok) => {
        if (ok) toast(messages[where] || "Готово");
      });
  }

  function createChipList(title, items) {
    if (!items || items.length === 0) return null;
    const fragment = document.createDocumentFragment();
    const heading = document.createElement("h3");
    heading.className = "results-heading";
    heading.textContent = title;
    fragment.append(heading);
    const chips = document.createElement("div");
    chips.className = "chips";
    for (const item of items) {
      const chip = document.createElement("span");
      chip.className = "chip";
      chip.textContent = item && item.title ? item.title : (item && item.name ? item.name : "");
      chips.append(chip);
    }
    fragment.append(chips);
    return fragment;
  }

  function renderSearch(data) {
    const container = $("search-results");
    container.replaceChildren();
    const status = $("search-status");

    const tracks = Array.isArray(data.tracks) ? data.tracks : [];
    const artists = Array.isArray(data.artists) ? data.artists : [];
    const albums = Array.isArray(data.albums) ? data.albums : [];

    if (tracks.length === 0 && artists.length === 0 && albums.length === 0) {
      status.textContent = "Ничего не найдено";
      status.hidden = false;
      return;
    }
    status.hidden = true;

    const artistFragment = createChipList("Исполнители", artists);
    if (artistFragment) container.append(artistFragment);
    const albumFragment = createChipList("Альбомы", albums);
    if (albumFragment) container.append(albumFragment);

    if (tracks.length > 0) {
      const heading = document.createElement("h3");
      heading.className = "results-heading";
      heading.textContent = "Треки";
      container.append(heading);

      for (const track of tracks) {
        const row = document.createElement("div");
        row.className = "result-row";

        const image = document.createElement("img");
        image.className = "result-cover";
        image.alt = "";
        image.hidden = true;
        if (track.cover) setCoverImage(image, track.cover, null);

        const info = document.createElement("div");
        info.className = "result-info";
        const title = document.createElement("div");
        title.className = "result-title";
        title.textContent = track.title || "Без названия";
        const meta = document.createElement("div");
        meta.className = "result-meta";
        const pieces = [];
        if (artistNames(track)) pieces.push(artistNames(track));
        if (track.album && track.album.title) pieces.push(track.album.title);
        if (track.durationMs) pieces.push(formatTime(track.durationMs));
        meta.textContent = pieces.join(" · ");
        info.append(title, meta);

        const actions = document.createElement("div");
        actions.className = "result-actions";
        for (const action of [
          { label: "Слушать", where: "now" },
          { label: "Следующим", where: "next" },
          { label: "В очередь", where: "end" },
        ]) {
          const button = document.createElement("button");
          button.type = "button";
          button.className = "btn small" + (action.where === "now" ? " primary" : "");
          button.textContent = action.label;
          button.addEventListener("click", () => addTrack(track.id, action.where));
          actions.append(button);
        }

        row.append(image, info, actions);
        container.append(row);
      }
    }
  }

  async function runSearch() {
    const input = $("search-input");
    const query = input.value.trim();
    const status = $("search-status");
    const container = $("search-results");

    if (!query) {
      state.searchSeq += 1;
      container.replaceChildren();
      status.hidden = true;
      return;
    }

    const sequence = ++state.searchSeq;
    status.textContent = "Ищем…";
    status.hidden = false;

    try {
      const data = await api("/api/search?q=" + encodeURIComponent(query));
      if (sequence !== state.searchSeq) return;
      if (data) renderSearch(data);
    } catch (error) {
      if (sequence !== state.searchSeq || !error) return;
      if (error.status === 401) return;
      status.hidden = false;
      if (error.status === 429) {
        status.textContent = "Слишком часто — подождите немного";
      } else if (error.status === 503 || error.status === 502) {
        status.textContent = "Поиск сейчас недоступен";
      } else {
        status.textContent = "Не удалось выполнить поиск";
      }
    }
  }

  function handleKicked(reason) {
    stopEverything();
    if (reason === "new_code") {
      showFatal("Код доступа обновлён. Откройте новую ссылку или QR-код из настроек YaMusic.");
    } else if (reason === "disabled") {
      showFatal("Пульт выключен в приложении YaMusic.");
    } else {
      showFatal("Подключение закрыто. Откройте ссылку из настроек YaMusic ещё раз.");
    }
  }

  function handleSseBlock(block) {
    let event = "message";
    const dataLines = [];
    for (const line of block.split("\n")) {
      if (!line || line.startsWith(":")) continue;
      if (line.startsWith("event:")) event = line.slice(6).trim();
      else if (line.startsWith("data:")) dataLines.push(line.slice(5).trimStart());
    }
    if (dataLines.length === 0) return;

    let data;
    try {
      data = JSON.parse(dataLines.join("\n"));
    } catch (_) {
      return;
    }

    if (event === "player") {
      state.player = data;
      state.lastPlayerAt = performance.now();
      renderPlayer();
    } else if (event === "queue") {
      if (!state.queue.revision || data.revision !== state.queue.revision) {
        loadQueue();
      }
    } else if (event === "kicked") {
      handleKicked(data.reason || "");
    }
  }

  function scheduleReconnect() {
    if (state.stopped || state.reconnectTimer !== null) return;
    const delay = Math.min(5000, 800 * Math.pow(2, Math.min(state.sseRetry, 4)));
    state.sseRetry += 1;
    setConnection("off", "Нет связи");
    state.reconnectTimer = setTimeout(() => {
      state.reconnectTimer = null;
      connectEvents();
    }, delay);
  }

  async function connectEvents() {
    if (state.stopped) return;
    if (state.sseAbort) state.sseAbort.abort();
    const controller = new AbortController();
    state.sseAbort = controller;
    setConnection("off", "Подключение…");

    let response;
    try {
      response = await fetch("/api/events", {
        headers: authHeaders(),
        cache: "no-store",
        credentials: "omit",
        signal: controller.signal,
      });
    } catch (_) {
      if (!controller.signal.aborted) scheduleReconnect();
      return;
    }

    if (response.status === 401) {
      stopEverything();
      showFatal("Ссылка устарела. Откройте новую ссылку или QR-код из настроек YaMusic.");
      return;
    }
    if (!response.ok || !response.body) {
      scheduleReconnect();
      return;
    }

    setConnection("on", "Онлайн");
    state.sseRetry = 0;

    const reader = response.body.getReader();
    const decoder = new TextDecoder();
    let buffer = "";
    try {
      while (true) {
        const { done, value } = await reader.read();
        if (done) break;
        buffer += decoder.decode(value, { stream: true });
        let boundary = buffer.indexOf("\n\n");
        while (boundary >= 0) {
          const block = buffer.slice(0, boundary);
          buffer = buffer.slice(boundary + 2);
          handleSseBlock(block);
          boundary = buffer.indexOf("\n\n");
        }
      }
    } catch (_) {
      if (controller.signal.aborted) return;
    }
    if (!controller.signal.aborted && !state.stopped) scheduleReconnect();
  }

  function bindUi() {
    $("prev").addEventListener("click", () => sendAction("/api/player/previous"));
    $("next").addEventListener("click", () => sendAction("/api/player/next"));

    $("play").addEventListener("click", () => {
      const playing = state.player && state.player.playing;
      sendAction(playing ? "/api/player/pause" : "/api/player/play");
    });

    $("shuffle").addEventListener("click", () => {
      if (!state.player) return;
      const next = !state.player.shuffle;
      state.player.shuffle = next;
      renderPlayer();
      sendAction("/api/player/shuffle", { on: next });
    });

    $("repeat").addEventListener("click", () => {
      if (!state.player) return;
      const order = ["off", "all", "one"];
      const current = order.indexOf(state.player.repeat);
      const next = order[(current + 1 + order.length) % order.length];
      state.player.repeat = next;
      renderPlayer();
      sendAction("/api/player/repeat", { mode: next });
    });

    const seek = $("seek");
    seek.addEventListener("input", () => {
      state.seeking = true;
      $("position").textContent = formatTime(Number(seek.value));
    });
    seek.addEventListener("change", () => {
      const positionMs = Math.max(0, Math.round(Number(seek.value) || 0));
      state.seeking = false;
      if (state.player) {
        state.player.positionMs = positionMs;
        state.lastPlayerAt = performance.now();
        updateProgress();
      }
      sendAction("/api/player/seek", { positionMs: positionMs });
    });

    const volume = $("volume");
    volume.addEventListener("input", () => {
      if (state.player) state.player.volume = Number(volume.value);
    });
    volume.addEventListener("change", () => {
      const value = Math.max(0, Math.min(100, Math.round(Number(volume.value) || 0)));
      sendAction("/api/player/volume", { volume: value });
    });

    const form = $("search-form");
    form.addEventListener("submit", (event) => {
      event.preventDefault();
      if (state.searchTimer !== null) {
        clearTimeout(state.searchTimer);
        state.searchTimer = null;
      }
      runSearch();
    });

    $("search-input").addEventListener("input", () => {
      if (state.searchTimer !== null) clearTimeout(state.searchTimer);
      state.searchTimer = setTimeout(() => {
        state.searchTimer = null;
        runSearch();
      }, 420);
    });
  }

  async function boot() {
    $("app").hidden = false;
    bindUi();
    connectEvents();
    loadQueue();
    setInterval(updateProgress, 500);
  }

  boot();
})();
