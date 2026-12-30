// The site groups and the settings model, shared by the worker (importScripts)
// and the options page (<script>), so the two can never disagree about what
// "News" covers or which mode an existing install is in.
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

// Ticked for a new owner until their first save, so the page opens on a
// sensible list to edit rather than an empty one. Never saved on their behalf.
const STARTER_GROUPS = {
  allow: ['google', 'microsoft', 'meetings', 'reference'],
  block: ['social', 'video'],
};

const SETTINGS_DEFAULTS = {
  link: '', // full link copied from the cube dashboard's Focus link card
  // 'allow': only the chosen sites open while focusing. 'block': only the
  // chosen sites are held back. Left unset here: see effectiveMode().
  mode: '',
  allowGroups: [],
  allowlist: [], // bare domains of the owner's own
  blockGroups: [],
  blocklist: [],
  blockDuringBreaks: false, // by default a break is time the cube hands back
  intervalSec: 30, // floored to 30 s by chrome.alarms regardless
  failOpen: true, // an unreachable cube must not wall the whole browser
  notify: true, // say so on the desktop when a Pomodoro or a break is over
};

// Allow is the default for a new install. An install from before 0.6.0 has a
// saved link and a blocklist, and no mode: it stays in block mode, because
// switching it silently to allow would wall off everything the owner did not
// think to list the next time a timer started.
function effectiveMode(s) {
  if (s.mode === 'allow' || s.mode === 'block') return s.mode;
  return s.link ? 'block' : 'allow';
}

// The domains a mode resolves to: its ticked groups plus the owner's own list,
// without repeats, and the subdomains a block must step around.
function resolveSites(s) {
  const mode = effectiveMode(s);
  const groupIds = (mode === 'allow' ? s.allowGroups : s.blockGroups) || [];
  const own = (mode === 'allow' ? s.allowlist : s.blocklist) || [];
  const domains = new Set(own);
  const except = new Set();
  for (const g of SITE_GROUPS) {
    if (!groupIds.includes(g.id)) continue;
    g.sites.forEach((d) => domains.add(d));
    (g.except || []).forEach((d) => except.add(d));
  }
  return { mode, domains: [...domains], except: [...except] };
}
