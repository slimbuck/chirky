"use strict";
// The browser console as a site serves it (web/README.md, "Installed
// copy"): an entry page that names one release, and each release's files
// under releases/<fingerprint of its build.json>/. The published site keeps
// every release it has made; this keeps the workshop's last few, in the
// build store, so a page goes on finding the files of the build it is
// running after the build folder has moved on.

const fs = require("fs");
const path = require("path");
const store = require("../tools/build-store.cjs");
const { check } = require("../tools/build-manifest.cjs");

const KEPT = 30;

class Site {
  // directory: where `make web` leaves the browser build.
  constructor(directory, root = store.ROOT) {
    this.directory = directory; this.root = root;
    this.builds = new Map(); // identity -> manifest
    this.seen = ""; this.now = null;
  }

  // The build in the build folder now, kept: { identity, build }.
  current() {
    const file = path.join(this.directory, "build.json");
    const stat = fs.statSync(file), seen = `${stat.size}:${stat.mtimeMs}`;
    if (seen !== this.seen) {
      const build = check(JSON.parse(fs.readFileSync(file, "utf8")));
      if (build.target !== "web") throw new Error(`${file} is not a browser build`);
      store.keep(this.directory, build, this.root);
      const identity = store.identity(build);
      for (const gone of store.prune("web", KEPT, this.root))
        for (const [known, kept] of this.builds) if (kept.id === gone) this.builds.delete(known);
      this.builds.set(identity, build);
      this.now = { identity, build }; this.seen = seen;
    }
    return this.now;
  }

  // A release's manifest, or null when this workshop no longer has it.
  build(identity) {
    if (!this.builds.has(identity)) {
      const found = store.find("web", identity, this.root);
      if (found) this.builds.set(identity, found);
    }
    return this.builds.get(identity) || null;
  }

  // A release's page: the built one, pinned to its release, with what this
  // site adds to every page it serves.
  entry(identity, prefix, head = "") {
    const page = fs.readFileSync(this.file(identity, "index.html"), "utf8");
    if (!page.includes("<head>") || /<base\b/i.test(page)) throw new Error("The built page must have one unbased head");
    return page.replace("<head>", () => `<head>\n<base href="${prefix}${identity}/">${head}`);
  }

  // The kept file a release has at a path, or null.
  file(identity, name) {
    const build = this.build(identity);
    return build && Object.prototype.hasOwnProperty.call(build.files, name) ? store.filePath(build.files[name], this.root) : null;
  }
}

module.exports = { Site, KEPT };
