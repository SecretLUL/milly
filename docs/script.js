(() => {
  "use strict";

  // Single script for both language versions: /de/ is German, everything else is English.
  const DE = document.documentElement.lang === "de";

  const CONFIG = {
    githubOwner: "SecretLUL",
    githubRepo: "milly",
    directDownloadUrl: "",
    fallbackDownloadUrl: "https://github.com/SecretLUL/milly/releases/latest",
    storageAccentKey: "milly-landing-accent",
  };

  // --- 1. Accent color switcher (Amber / Ice Blue / Signal Red) ---
  const VALID_ACCENTS = new Set(["bernstein", "eisblau", "signalrot"]);
  const accentButtons = Array.from(document.querySelectorAll("[data-accent-choice]"));

  function applyAccent(choice, persist = false) {
    const accent = VALID_ACCENTS.has(choice) ? choice : "bernstein";
    document.documentElement.dataset.accent = accent;
    for (const btn of accentButtons) {
      btn.setAttribute("aria-pressed", btn.dataset.accentChoice === accent ? "true" : "false");
    }
    if (persist) {
      try {
        window.localStorage.setItem(CONFIG.storageAccentKey, accent);
      } catch {
        // Ignore if localStorage is disabled
      }
    }
  }

  try {
    const savedAccent = window.localStorage.getItem(CONFIG.storageAccentKey);
    if (savedAccent && VALID_ACCENTS.has(savedAccent)) {
      applyAccent(savedAccent, false);
    }
  } catch {
    // Default remains Amber
  }

  for (const btn of accentButtons) {
    btn.addEventListener("click", () => {
      applyAccent(btn.dataset.accentChoice || "bernstein", true);
    });
  }

  // --- 2. Hero-Showcase-Tabs ---
  const showcaseImage = document.getElementById("showcase-image");
  const showcaseCaption = document.getElementById("showcase-caption");
  const showcaseOpenBtn = document.getElementById("showcase-open-lightbox");
  const showcaseTabs = Array.from(document.querySelectorAll(".showcase-tab"));
  let activeGalleryIndex = 0;

  function selectShowcaseTab(tab) {
    if (!tab || !showcaseImage || !showcaseCaption) return;
    const src = tab.dataset.src || "";
    const alt = tab.dataset.alt || "";
    const caption = tab.dataset.caption || "";
    const idx = Number.parseInt(tab.dataset.galleryIndex || "0", 10);

    for (const t of showcaseTabs) {
      t.setAttribute("aria-selected", t === tab ? "true" : "false");
    }

    if (src) showcaseImage.src = src;
    showcaseImage.alt = alt;
    showcaseCaption.textContent = caption;
    activeGalleryIndex = Number.isNaN(idx) ? 0 : idx;
  }

  for (const tab of showcaseTabs) {
    tab.addEventListener("click", () => selectShowcaseTab(tab));
  }

  // --- 3. Lightbox for gallery & hero image ---
  const galleryTriggers = Array.from(document.querySelectorAll("[data-gallery-item]"));
  const galleryItems = galleryTriggers.map((btn) => {
    const img = btn.querySelector("img");
    return {
      src: btn.dataset.src || (img ? img.src : ""),
      caption: btn.dataset.caption || "",
      alt: img ? img.alt : btn.dataset.caption || "",
    };
  });

  const lightbox = document.getElementById("lightbox");
  const lightboxImage = document.getElementById("lightbox-image");
  const lightboxCaption = document.getElementById("lightbox-caption");
  const lightboxCounter = document.getElementById("lightbox-counter");
  const lightboxPrev = document.getElementById("lightbox-prev");
  const lightboxNext = document.getElementById("lightbox-next");
  const lightboxClose = document.getElementById("lightbox-close");

  let currentLightboxIndex = 0;
  let lastFocusedElement = null;

  function renderLightbox(index) {
    if (!galleryItems.length || !lightboxImage || !lightboxCaption || !lightboxCounter) return;
    const total = galleryItems.length;
    currentLightboxIndex = ((index % total) + total) % total;
    const item = galleryItems[currentLightboxIndex];
    lightboxImage.src = item.src;
    lightboxImage.alt = item.alt;
    lightboxCaption.textContent = item.caption;
    lightboxCounter.textContent = `${currentLightboxIndex + 1} / ${total}`;
  }

  function openLightbox(index, triggerElement) {
    if (!lightbox || !galleryItems.length) return;
    lastFocusedElement = triggerElement || document.activeElement;
    renderLightbox(index);
    lightbox.hidden = false;
    document.body.style.overflow = "hidden";
    if (lightboxClose) lightboxClose.focus();
  }

  function closeLightbox() {
    if (!lightbox || lightbox.hidden) return;
    lightbox.hidden = true;
    document.body.style.overflow = "";
    if (lastFocusedElement && typeof lastFocusedElement.focus === "function") {
      lastFocusedElement.focus();
    }
    lastFocusedElement = null;
  }

  galleryTriggers.forEach((btn, idx) => {
    btn.addEventListener("click", () => openLightbox(idx, btn));
  });

  if (showcaseOpenBtn) {
    showcaseOpenBtn.addEventListener("click", () => {
      openLightbox(activeGalleryIndex, showcaseOpenBtn);
    });
  }

  if (lightboxPrev) {
    lightboxPrev.addEventListener("click", () => renderLightbox(currentLightboxIndex - 1));
  }
  if (lightboxNext) {
    lightboxNext.addEventListener("click", () => renderLightbox(currentLightboxIndex + 1));
  }
  if (lightboxClose) {
    lightboxClose.addEventListener("click", closeLightbox);
  }

  if (lightbox) {
    lightbox.addEventListener("click", (event) => {
      if (event.target === lightbox) {
        closeLightbox();
      }
    });
  }

  document.addEventListener("keydown", (event) => {
    if (!lightbox || lightbox.hidden) return;
    if (event.key === "Escape") {
      event.preventDefault();
      closeLightbox();
    } else if (event.key === "ArrowLeft") {
      event.preventDefault();
      renderLightbox(currentLightboxIndex - 1);
    } else if (event.key === "ArrowRight") {
      event.preventDefault();
      renderLightbox(currentLightboxIndex + 1);
    }
  });

  // --- 4. GitHub Releases auto-fetch (silent fallback if offline or unavailable) ---
  function pickWindowsInstallerAsset(assets) {
    if (!Array.isArray(assets)) return null;
    const valid = assets.filter((a) => a && typeof a.name === "string" && a.browser_download_url);

    const exes = valid.filter((a) => a.name.toLowerCase().endsWith(".exe"));
    if (exes.length) {
      return {
        asset: exes.find((a) => /setup|installer|milly/i.test(a.name)) || exes[0],
        kindLabel: "Installer (.exe)",
      };
    }

    const zips = valid.filter((a) => a.name.toLowerCase().endsWith(".zip"));
    if (zips.length) {
      return {
        asset: zips.find((a) => /milly|win|windows/i.test(a.name)) || zips[0],
        kindLabel: "ZIP",
      };
    }

    return null;
  }

  async function hydrateLatestRelease() {
    const primaryBtn = document.getElementById("primary-download-btn");
    const secondaryBtn = document.getElementById("secondary-download-btn");
    const releaseMeta = document.getElementById("release-meta");
    const bannerInfo = document.getElementById("banner-release-info");

    if (CONFIG.directDownloadUrl) {
      for (const btn of [primaryBtn, secondaryBtn]) {
        if (btn) btn.href = CONFIG.directDownloadUrl;
      }
      return;
    }

    const apiUrl = `https://api.github.com/repos/${CONFIG.githubOwner}/${CONFIG.githubRepo}/releases/latest`;
    try {
      const response = await window.fetch(apiUrl, {
        headers: { Accept: "application/vnd.github+json" },
      });
      if (!response.ok) return;
      const release = await response.json();
      if (!release || typeof release !== "object") return;

      const picked = pickWindowsInstallerAsset(release.assets);
      const asset = picked ? picked.asset : null;
      const downloadUrl =
        (asset && asset.browser_download_url) ||
        release.html_url ||
        CONFIG.fallbackDownloadUrl;

      for (const btn of [primaryBtn, secondaryBtn]) {
        if (btn) btn.href = downloadUrl;
      }

      const parts = [];
      if (release.tag_name) parts.push(`Version ${release.tag_name}`);
      if (asset && typeof asset.size === "number" && asset.size > 0) {
        const sizeMb = (asset.size / (1024 * 1024)).toFixed(1).replace(".", DE ? "," : ".");
        parts.push(`${sizeMb} MB ${picked.kindLabel}`);
      } else {
        parts.push("Windows 64-Bit Installer (.exe)");
      }
      if (release.published_at) {
        const date = new Date(release.published_at);
        if (!Number.isNaN(date.getTime())) {
          parts.push(
            date.toLocaleDateString(DE ? "de-DE" : "en-US", {
              day: "2-digit",
              month: "2-digit",
              year: "numeric",
            })
          );
        }
      }
      parts.push((DE ? "Mit Auto-Updater" : "With auto-updater"));

      if (releaseMeta && parts.length) {
        releaseMeta.textContent = parts.join(" \u00b7 ");
      }
      if (bannerInfo && release.tag_name) {
        bannerInfo.textContent = (DE ? `Aktuellen Windows-Installer (${release.tag_name}) direkt über GitHub Releases laden.` : `Download the latest Windows installer (${release.tag_name}) directly from GitHub Releases.`);
      }
    } catch {
      // Silent fallback to default release link
    }
  }

  function appendFormattedInline(target, rawText) {
    // Render `code`, ***bold+italic***, **bold**, and *italic* safely via DOM nodes (no innerHTML).
    // Match `code` first so asterisks inside code spans (e.g. `workbench_*.cpp`) stay literal,
    // and recurse inside bold/italic spans so nested tokens like **`14`** render cleanly.
    const tokenRe =
      /`([^`]+)`|\*\*\*(?!\s)((?:`[^`]+`|[^*`])+?)(?<!\s)\*\*\*|\*\*(?!\s)((?:`[^`]+`|(?<!\*)\*(?!\*)|[^*`])+?)(?<!\s)\*\*|(?<!\*)\*(?!\*|\s)((?:`[^`]+`|[^*`])+?)(?<!\*|\s)\*(?!\*)/g;
    let lastIndex = 0;
    let match;
    while ((match = tokenRe.exec(rawText)) !== null) {
      if (match.index > lastIndex) {
        target.append(document.createTextNode(rawText.slice(lastIndex, match.index)));
      }
      if (match[1] !== undefined) {
        const code = document.createElement("code");
        code.textContent = match[1];
        target.append(code);
      } else if (match[2] !== undefined) {
        const strong = document.createElement("strong");
        const em = document.createElement("em");
        appendFormattedInline(em, match[2]);
        strong.append(em);
        target.append(strong);
      } else if (match[3] !== undefined) {
        const strong = document.createElement("strong");
        appendFormattedInline(strong, match[3]);
        target.append(strong);
      } else if (match[4] !== undefined) {
        const em = document.createElement("em");
        appendFormattedInline(em, match[4]);
        target.append(em);
      }
      lastIndex = match.index + match[0].length;
    }
    if (lastIndex < rawText.length) {
      target.append(document.createTextNode(rawText.slice(lastIndex)));
    }
  }

  function extractReleaseGroups(body) {
    if (typeof body !== "string" || !body.trim()) return [];
    const groups = [];
    let current = null;
    for (const rawLine of body.split(/\r?\n/)) {
      const line = rawLine.trim();
      if (!line) continue;
      const h3 = /^###\s+(.+)$/.exec(line);
      if (h3) {
        const title = h3[1].replace(/[`*_]/g, "").trim();
        if (title) {
          current = { title, bullets: [] };
          groups.push(current);
        }
        continue;
      }
      if (/^##\s+/.test(line)) {
        current = null;
        continue;
      }
      if (current && /^[-*•]\s+/.test(line)) {
        const item = line.replace(/^[-*•]\s+/, "").trim();
        if (item && current.bullets.length < 3) {
          current.bullets.push(item);
        }
      }
    }
    return groups.filter((g) => g.bullets.length > 0).slice(0, 3);
  }

  function extractReleaseBullets(body) {
    if (typeof body !== "string" || !body.trim()) return [];
    const lines = body
      .split(/\r?\n/)
      .map((line) => line.trim())
      .filter((line) => /^[-*•]\s+/.test(line))
      .map((line) => line.replace(/^[-*•]\s+/, "").trim())
      .filter(Boolean);
    return lines.slice(0, 6);
  }

  function createReleaseCard(release) {
    const article = document.createElement("article");
    article.className = "changelog-entry";
    article.dataset.version = release.tag_name || "";

    const head = document.createElement("header");
    head.className = "changelog-head";

    const titleGroup = document.createElement("div");
    titleGroup.className = "changelog-title-group";

    const badge = document.createElement("span");
    badge.className = "version-badge";
    badge.textContent = release.tag_name || "Update";

    const heading = document.createElement("h3");
    heading.textContent = release.name || `Release ${release.tag_name || ""}`.trim();

    titleGroup.append(badge, heading);

    const meta = document.createElement("div");
    meta.className = "changelog-meta";

    if (release.published_at) {
      const date = new Date(release.published_at);
      if (!Number.isNaN(date.getTime())) {
        const dateSpan = document.createElement("span");
        dateSpan.textContent = date.toLocaleDateString(DE ? "de-DE" : "en-US", {
          day: "2-digit",
          month: "2-digit",
          year: "numeric",
        });
        meta.appendChild(dateSpan);
      }
    }

    if (release.html_url) {
      const link = document.createElement("a");
      link.className = "inline-link";
      link.href = release.html_url;
      link.target = "_blank";
      link.rel = "noopener noreferrer";
      link.textContent = (DE ? "Auf GitHub ansehen" : "View on GitHub");
      meta.appendChild(link);
    }

    head.append(titleGroup, meta);
    article.appendChild(head);

    // Structured 3-column layout (matching curated v1.0 / v2.0.0 cards) when the release
    // body defines multiple `###` sections; otherwise compact single-group fallback.
    const groups = extractReleaseGroups(release.body);
    if (groups.length >= 2) {
      const grid = document.createElement("div");
      grid.className = "changelog-groups";
      const tagClasses = ["tag-new", "tag-coop", "tag-tech"];
      groups.forEach((g, idx) => {
        const box = document.createElement("div");
        box.className = "changelog-group";

        const tag = document.createElement("span");
        tag.className = `changelog-tag ${tagClasses[idx % tagClasses.length]}`;
        tag.textContent = g.title;

        const ul = document.createElement("ul");
        ul.className = "changelog-bullets";
        for (const text of g.bullets) {
          const li = document.createElement("li");
          appendFormattedInline(li, text);
          ul.appendChild(li);
        }

        box.append(tag, ul);
        grid.appendChild(box);
      });
      article.appendChild(grid);
    } else {
      const bullets = extractReleaseBullets(release.body);
      if (bullets.length) {
        const group = document.createElement("div");
        group.className = "changelog-group";

        const tag = document.createElement("span");
        tag.className = "changelog-tag tag-new";
        tag.textContent = (DE ? "Release-Hinweise" : "Release notes");

        const ul = document.createElement("ul");
        ul.className = "changelog-bullets";
        for (const text of bullets) {
          const li = document.createElement("li");
          appendFormattedInline(li, text);
          ul.appendChild(li);
        }

        group.append(tag, ul);
        article.appendChild(group);
      }
    }

    return article;
  }

  function parseSemver(tag) {
    const m = /^v?(\d+)\.(\d+)(?:\.(\d+))?/.exec((tag || "").trim());
    if (!m) return null;
    return [Number(m[1]), Number(m[2]), Number(m[3] || 0)];
  }

  function compareSemver(a, b) {
    for (let i = 0; i < 3; i += 1) {
      if (a[i] !== b[i]) return a[i] - b[i];
    }
    return 0;
  }

  async function hydrateChangelog() {
    const list = document.getElementById("changelog-list");
    if (!list) return;

    const apiUrl = `https://api.github.com/repos/${CONFIG.githubOwner}/${CONFIG.githubRepo}/releases?per_page=5`;
    try {
      const response = await window.fetch(apiUrl, {
        headers: { Accept: "application/vnd.github+json" },
      });
      if (!response.ok) return;
      const releases = await response.json();
      if (!Array.isArray(releases)) return;

      const existingTags = new Set();
      let highestStatic = null;
      for (const el of list.querySelectorAll("[data-version]")) {
        const norm = (el.dataset.version || "").trim().toLowerCase();
        if (!norm) continue;
        existingTags.add(norm);
        const parsed = parseSemver(norm);
        if (parsed && (!highestStatic || compareSemver(parsed, highestStatic) > 0)) {
          highestStatic = parsed;
        }
      }

      const newCards = [];
      for (const release of releases) {
        if (!release || release.draft || !release.tag_name) continue;
        const norm = release.tag_name.trim().toLowerCase();
        if (existingTags.has(norm)) continue;
        const parsed = parseSemver(norm);
        // Only prepend releases strictly newer than the latest curated static entry
        if (highestStatic && parsed && compareSemver(parsed, highestStatic) <= 0) continue;
        existingTags.add(norm);
        newCards.push(createReleaseCard(release));
      }

      for (let i = newCards.length - 1; i >= 0; i -= 1) {
        list.prepend(newCards[i]);
      }
    } catch {
      // Silent fallback to static changelog
    }
  }

  hydrateLatestRelease();
  hydrateChangelog();

  // --- 6. Copy AI setup prompt ---
  const copyButtons = Array.from(document.querySelectorAll("[data-copy-prompt]"));
  for (const btn of copyButtons) {
    btn.addEventListener("click", async () => {
      const targetId = btn.dataset.copyTarget || "";
      const targetEl = targetId ? document.getElementById(targetId) : null;
      const text = targetEl ? targetEl.textContent.replace(/\s+/g, " ").trim() : "";
      if (!text) return;

      let copied = false;
      if (navigator.clipboard && typeof navigator.clipboard.writeText === "function") {
        try {
          await navigator.clipboard.writeText(text);
          copied = true;
        } catch {
          copied = false;
        }
      }
      if (!copied) {
        const helper = document.createElement("textarea");
        helper.value = text;
        helper.setAttribute("readonly", "");
        helper.style.position = "fixed";
        helper.style.opacity = "0";
        document.body.appendChild(helper);
        helper.select();
        try {
          copied = document.execCommand("copy");
        } catch {
          copied = false;
        }
        helper.remove();
      }

      if (copied) {
        const origLabel = btn.dataset.origLabel || btn.textContent.trim();
        btn.dataset.origLabel = origLabel;
        btn.textContent = (DE ? "Kopiert!" : "Copied!");
        btn.classList.add("is-copied");
        window.clearTimeout(Number(btn.dataset.resetTimer || "0"));
        btn.dataset.resetTimer = String(
          window.setTimeout(() => {
            btn.textContent = origLabel;
            btn.classList.remove("is-copied");
          }, 2500)
        );
      }
    });
  }
})();
