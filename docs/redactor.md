# The redactor: what never leaves your computer

[Prompts, evidence](prompts.md), benchmark reports and the answers of [Pitwall](pitwall.md) go through the redactor first.
Stability: **experimental** (its API may change before 1.0).

## What it hides

The redactor (`GubbinsRedactor`, in the core) runs on the whole prompt after the template is filled,
and on each evidence bundle, so a path inside an error message is caught as well as one in a field.
`GubbinsRedactor.for_this_game()` is told the project's folder (`ProjectSettings.globalize_path("res://")`),
the user data folder, the user names (the `USERNAME`, `USER` and `LOGNAME` environment variables and
the home folder's own name) and the host names (the machine's own, from the operating system:
`GetComputerNameExW` on Windows, its NetBIOS, DNS host and full names, and `gethostname` on Linux,
since a desktop launch's environment often lacks them; then `COMPUTERNAME`, `HOSTNAME` and `HOST`); a
tool sets them itself. It makes one pass over the text, and each place is matched by the first rule that matches
there:

- **Paths.** An absolute path starts with a drive letter, a colon and a slash of either kind; two
  backslashes or two slashes (a network path); a slash after a space, an opening bracket or quote,
  one of `= , ; |`, or the start (never after a colon, so `res://` and web links pass); or a tilde and a slash. It runs to
  a space, a quote, a backtick or one of `< > | * ?`, and on past a single space into a word that
  holds a slash and starts no path of its own (a folder with a space in its name), less closing
  punctuation. One inside the project's folder becomes `res://` and the rest with forward slashes;
  one inside the user data folder `user://` and the rest (each folder matched as it is, spaces and
  all; drive-letter and network paths without regard to case or slash kind); any other is
  `<outside project>`. A single-slash path needs two parts. A path under `/root` counts as the root
  user's home only when it holds a dot before any colon: Godot's node paths start with `/root`, and a
  node's name never holds a dot, so `/root/Main/Player` is kept.
- **Email addresses** become `<email>`.
- **Secrets by name**: after a name such as `password`, `token`, `secret`, `credentials` or `api_key` and a `:` or `=`,
  all the rest of that block of the prompt goes, and a mark says so: `[hidden: the rest of this entry after
  the word password]`. The redactor does not look for the end of the value, because a wrong guess would show a
  part of it. The words of a name are compared, so `DBPassword` and `db_password` are both known, and
  `tokenizer` is kept. In the JSON of a bundle, each text is a block of its own, and only the value of a
  secret key goes.
- **Keys**: a private key block, the user and password in a web address, and the key after `Bearer` or
  `Basic` become `<token>`.
- **IP addresses**, IPv4 (four numbers of 0 to 255) and IPv6 (hexadecimal groups joined by colons,
  with a `::`, six groups or more, or three or more with a letter, so a time such as `12:30:45` is
  kept), become `<ip address>`.
- **Tokens**: a run of letters, digits and `+ = _ -` that is 32 hexadecimal digits or more, a UUID,
  16 characters or more after a well-known key prefix (such as GitHub's, GitLab's, Slack's, Stripe's,
  AWS's and Google's), or 24 characters or more with at least two digits, two capitals and two small
  letters that changes between them at least once every two characters (random text does; a long
  CamelCase name with a number does not), becomes `<token>`.
- **Names**: each user and host name (and a host name's first label), without regard to case, where
  no letter or digit touches it on either side, becomes `<user>` or `<host>`. A name of fewer than
  three characters and the generic account names (`root`, `admin`, `administrator`, `user`, `users`,
  `guest`, `runner`, `default`, `public`, `home`, `localhost`) are left: they identify no one and are
  everyday words.

In doubt, it takes out too much rather than too little. Still, no list of names is complete, so it cannot
prove that a text holds nothing private. Read a prompt or a bundle before you share it.

It counts what it did by kind: `project_path`, `user_path`, `outside_path`, `user_name`, `host_name`,
`email`, `ip_address` and `token` (`get_counts()`, `GubbinsPrompt.get_redactions()`). Its rules are
prepared once, when an input changes; a redaction allocates (it runs on a copy, never in a frame).
