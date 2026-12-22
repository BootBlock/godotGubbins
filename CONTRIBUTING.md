# Contributing to godotGubbins

I appreciate that you want to contribute. Please contribute by opening an issue on the
[issue tracker](https://github.com/BootBlock/godotGubbins/issues/new/choose) with your bug report,
feature request or other idea, rather than by submitting code: the project iterates at a very high
speed, so code submissions cannot be taken. Pull requests are closed automatically with a pointer
back here, so please do not spend time on one.

Your ideas, reports and evidence are what shape the suite, so an issue is the most useful thing
you can send.

## Opening a good issue

Pick the form that fits:

- **Bug report**: something in godotGubbins does not work as it should.
- **Feature request**: something the suite could do to help with your game. Describe the problem
  you have first; a clear problem helps more than a proposed solution.
- **Performance problem**: a figure, verdict or piece of advice that looks wrong, or a problem in
  your game the suite did not catch.

Before you post, search the existing issues; adding detail to one that matches helps more than a
duplicate.

## Evidence for a performance problem

Attach the finding's **evidence bundle**, or paste the **prompt** the suite copies for it. In the
findings view, press **Copy prompt for an agent** on the finding, then **Export the evidence
bundle** in the preview: it writes a JSON file and a CSV file of the same name to
`user://gubbins/evidence/` (Godot's user data folder for your project; **Project > Open User Data
Folder** in the editor opens it), and attach both to the issue. From a script,
`GubbinsEvidenceWriter.new().write(GubbinsEvidence.gather(finding))` writes the same bundle. Both
pass the suite's redaction before you see them, which removes local paths, user and machine names,
email addresses, IP addresses and tokens. Check the preview and the files, and remove anything else
you do not want to share.

If the problem is a change that made your game slower or faster, a **benchmark report** helps too: the
JSON file that the benchmark script writes, or the table it prints (see
[docs/benchmark.md](docs/benchmark.md)). The suite redacts the texts in it, such as your options, but the
names that you gave to conditions, figures and settings stay as you wrote them.

Please describe hardware as classes (an 8-core desktop CPU, an 8 GB mid-range GPU), never serial
numbers.

## Conduct

Be kind and specific. Issues are read by a person.
