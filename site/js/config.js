/**
 * PLANET-AI — Shared Configuration
 * Stores and retrieves the Cloud Run API URL from localStorage.
 * All dashboard pages load this file first.
 */

const PLANET_CONFIG = {
  STORAGE_KEY: "planet_api_url",

  /** Get the saved Cloud Run URL, or null if not set */
  getApiUrl() {
    return localStorage.getItem(this.STORAGE_KEY) || null;
  },

  /** Save the Cloud Run URL */
  setApiUrl(url) {
    // Normalize: remove trailing slash
    const clean = url.trim().replace(/\/$/, "");
    localStorage.setItem(this.STORAGE_KEY, clean);
    return clean;
  },

  /** Check if configured */
  isConfigured() {
    const url = this.getApiUrl();
    return url && url.startsWith("https://");
  },

  /** Redirect to setup if not configured (call from each dashboard) */
  requireSetup(returnPath) {
    if (!this.isConfigured()) {
      const redirect = returnPath || window.location.pathname;
      window.location.href = `/setup.html?return=${encodeURIComponent(redirect)}`;
      return false;
    }
    return true;
  },

  /** Build full API endpoint URL */
  endpoint(path) {
    const base = this.getApiUrl() || "";
    return base + path;
  }
};
