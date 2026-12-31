// The site groups and the settings model, shared by the background script and
// the options page, so the two can never disagree about what "News" covers or
// which list a side uses. Loaded after browser.js, which supplies `api`.
//
// Every entry is a bare domain, matched as declarativeNetRequest's
// requestDomains does: "bbc.co.uk" also covers "www.bbc.co.uk" and
// "sport.bbc.co.uk". So a group lists the narrowest domain that does the job -
// "docs.google.com" rather than "google.com", which would also let News and
// Gemini through in allow mode.
//
// `use` says which mode a group is usually chosen in, and only orders the
// list: any group can be allowed or blocked. `except` names subdomains a block
// must never catch, because they are work wearing a shopping site's domain.

const SITE_GROUPS = [
  // Usually blocked.
  { id: 'social', name: 'Social', use: 'block', sites: [
    'facebook.com', 'instagram.com', 'x.com', 'twitter.com', 'tiktok.com',
    'snapchat.com', 'reddit.com', 'threads.net', 'threads.com', 'bsky.app',
    'linkedin.com', 'pinterest.com', 'tumblr.com', 'mastodon.social'] },
  { id: 'news', name: 'News', use: 'block', sites: [
    'bbc.co.uk', 'bbc.com', 'cnn.com', 'theguardian.com', 'nytimes.com',
    'washingtonpost.com', 'dailymail.co.uk', 'independent.co.uk',
    'telegraph.co.uk', 'thetimes.co.uk', 'thetimes.com', 'news.sky.com',
    'reuters.com', 'apnews.com', 'foxnews.com', 'nbcnews.com', 'huffpost.com',
    'news.google.com', 'news.yahoo.com', 'ft.com', 'economist.com',
    'metro.co.uk', 'thesun.co.uk', 'mirror.co.uk', 'aljazeera.com', 'npr.org',
    'bloomberg.com', 'politico.com', 'news.ycombinator.com'] },
  { id: 'video', name: 'Video and streaming', use: 'block', sites: [
    'youtube.com', 'netflix.com', 'twitch.tv', 'disneyplus.com',
    'primevideo.com', 'hulu.com', 'max.com', 'vimeo.com', 'dailymotion.com',
    'nowtv.com', 'channel4.com', 'itv.com', 'crunchyroll.com', 'tv.apple.com'] },
  { id: 'shopping', name: 'Shopping', use: 'block',
    sites: [
      'amazon.com', 'amazon.co.uk', 'ebay.com', 'ebay.co.uk', 'etsy.com',
      'aliexpress.com', 'temu.com', 'shein.com', 'asos.com', 'argos.co.uk',
      'vinted.co.uk', 'vinted.com', 'johnlewis.com'],
    // The AWS console lives under amazon.com.
    except: ['aws.amazon.com'] },
  { id: 'games', name: 'Games', use: 'block', sites: [
    'steampowered.com', 'steamcommunity.com', 'epicgames.com', 'roblox.com',
    'chess.com', 'lichess.org', 'ign.com', 'gamespot.com', 'poki.com',
    'crazygames.com', 'miniclip.com', 'itch.io'] },
  { id: 'sport', name: 'Sport', use: 'block', sites: [
    'espn.com', 'espncricinfo.com', 'skysports.com', 'theathletic.com',
    'goal.com', 'bleacherreport.com', 'nfl.com', 'nba.com',
    'premierleague.com', 'flashscore.com', 'flashscore.co.uk'] },
  { id: 'messaging', name: 'Messaging', use: 'block', sites: [
    'whatsapp.com', 'messenger.com', 'discord.com', 'telegram.org'] },

  // Usually allowed. Each office suite brings its own sign-in page, or allow
  // mode would let the document through and stop the login in front of it.
  { id: 'google', name: 'Google Workspace', use: 'allow', sites: [
    'docs.google.com', 'drive.google.com', 'mail.google.com',
    'calendar.google.com', 'meet.google.com', 'keep.google.com',
    'chat.google.com', 'accounts.google.com', 'googleusercontent.com'] },
  { id: 'microsoft', name: 'Microsoft 365', use: 'allow', sites: [
    'office.com', 'microsoft365.com', 'office365.com', 'sharepoint.com',
    'onedrive.com', 'live.com', 'teams.microsoft.com', 'outlook.office.com',
    'login.microsoftonline.com', 'microsoftonline.com'] },
  { id: 'meetings', name: 'Chat and meetings', use: 'allow', sites: [
    'slack.com', 'zoom.us', 'teams.microsoft.com', 'meet.google.com',
    'webex.com', 'whereby.com'] },
  { id: 'projects', name: 'Notes and projects', use: 'allow', sites: [
    'notion.so', 'notion.site', 'trello.com', 'asana.com', 'atlassian.net',
    'atlassian.com', 'monday.com', 'linear.app', 'miro.com', 'figma.com',
    'airtable.com', 'clickup.com', 'todoist.com', 'evernote.com',
    'dropbox.com', 'box.com', 'overleaf.com'] },
  { id: 'code', name: 'Code', use: 'allow', sites: [
    'github.com', 'githubusercontent.com', 'gitlab.com', 'bitbucket.org',
    'stackoverflow.com', 'stackexchange.com', 'developer.mozilla.org',
    'npmjs.com', 'pypi.org', 'python.org', 'readthedocs.io', 'readthedocs.org',
    'devdocs.io', 'cppreference.com', 'arduino.cc', 'espressif.com'] },
  { id: 'reference', name: 'Search and reference', use: 'allow', sites: [
    'www.google.com', 'bing.com', 'duckduckgo.com', 'wikipedia.org',
    'wiktionary.org', 'britannica.com', 'dictionary.cambridge.org',
    'merriam-webster.com', 'wolframalpha.com', 'translate.google.com',
    'deepl.com'] },
  { id: 'research', name: 'Research papers', use: 'allow', sites: [
    'scholar.google.com', 'ncbi.nlm.nih.gov', 'arxiv.org', 'biorxiv.org',
    'medrxiv.org', 'nature.com', 'sciencedirect.com', 'springer.com',
    'wiley.com', 'jstor.org', 'researchgate.net', 'semanticscholar.org',
    'doi.org', 'zotero.org'] },
  { id: 'ai', name: 'AI assistants', use: 'allow', sites: [
    'claude.ai', 'chatgpt.com', 'openai.com', 'gemini.google.com',
    'perplexity.ai', 'copilot.microsoft.com'] },
];

// What a list holds when it is first used: the shared list for a new install,
// and a side's own list the first time a side is given one.
const STARTER_GROUPS = {
  allow: ['google', 'microsoft', 'meetings', 'reference'],
  block: ['social', 'video'],
};

function starterList() {
  return {
    // 'allow': only the chosen sites open while focusing. 'block': only the
    // chosen sites are held back.
    mode: 'allow',
    allowGroups: [...STARTER_GROUPS.allow],
    allowlist: [], // bare domains of the owner's own
    blockGroups: [...STARTER_GROUPS.block],
    blocklist: [],
  };
}

// The stored layout's version. 0.7.0 holds a shared list and a list per side
// where 0.6.0 held one list. The owner chose to start 0.7.0 from its defaults
// rather than carry the old list across (31 December 2026), so a stored
// layout of any other version is cleared whole, link included, and the
// settings page opens to set it again. See ensureSettingsLayout().
const SETTINGS_LAYOUT = 2;

const SIDES = [1, 2, 3, 4];

const SETTINGS_DEFAULTS = {
  layout: SETTINGS_LAYOUT,
  link: '', // full link copied from the cube dashboard's Focus link card
  shared: starterList(),
  // Per side, 'shared' or 'own'; a side's own list lives in lists[side].
  sideUse: { 1: 'shared', 2: 'shared', 3: 'shared', 4: 'shared' },
  lists: { 1: starterList(), 2: starterList(), 3: starterList(), 4: starterList() },
  // A break is time the cube hands back: every site open unless the owner
  // asks for the shared list to hold through it ('shared').
  breaks: 'open',
  intervalSec: 30, // floored to about 30 s by the browser's alarms
  failOpen: true, // an unreachable cube must not wall the whole browser
  notify: true, // say so on the desktop when a Pomodoro or a break is over
};

// True when it cleared something an earlier version stored, so the update
// can open the settings page for the owner to set the lock up again.
async function ensureSettingsLayout() {
  const stored = await api.storage.local.get(null);
  if (stored.layout === SETTINGS_LAYOUT) return false;
  await api.storage.local.clear();
  await api.storage.local.set({ layout: SETTINGS_LAYOUT });
  return Object.keys(stored).length > 0;
}

async function loadSettings() {
  const stored = await api.storage.local.get(SETTINGS_DEFAULTS);
  return { ...SETTINGS_DEFAULTS, ...stored };
}

// The list that governs this moment, or null for "hold nothing back". A work
// timer uses its side's list - its own, or the shared one; a side the cube
// does not name (0, or a cube from before 1.8) uses the shared list. A break
// holds nothing back unless the owner chose the shared list for breaks.
function listFor(s, side, onBreak) {
  if (onBreak) return s.breaks === 'shared' ? s.shared : null;
  if (SIDES.includes(side) && s.sideUse && s.sideUse[side] === 'own' && s.lists && s.lists[side]) {
    return s.lists[side];
  }
  return s.shared;
}

// The domains a list resolves to: its ticked groups plus the owner's own,
// without repeats, and the subdomains a block must step around.
function resolveList(list) {
  const mode = list.mode === 'block' ? 'block' : 'allow';
  const groupIds = (mode === 'allow' ? list.allowGroups : list.blockGroups) || [];
  const own = (mode === 'allow' ? list.allowlist : list.blocklist) || [];
  const domains = new Set(own);
  const except = new Set();
  for (const g of SITE_GROUPS) {
    if (!groupIds.includes(g.id)) continue;
    g.sites.forEach((d) => domains.add(d));
    (g.except || []).forEach((d) => except.add(d));
  }
  return { mode, domains: [...domains], except: [...except] };
}

// Every list the settings can put in force, for the permissions asked at Save.
function listsInUse(s) {
  const used = [s.shared];
  for (const side of SIDES) {
    if (s.sideUse[side] === 'own') used.push(s.lists[side]);
  }
  return used;
}
