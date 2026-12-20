This is an envelope budgeting app I whipped up an eternity ago when YNAB went subscription/cloud.

Every now and then I try other options. 

It's October 2026 and I still don't really like the workflows of the alternatives.

I still use this daily but I've mostly stopped working on the code. Feel free to run with it for non-commercial use.

Pros:

* Straight Win32 C++. Totally self contained. A single EXE is all you need. 
* The native file format is XML.
* No adds. No telemetry. 
* It's fast.
* It's Free.
* Cloud-free. All local.

Cons:
* Windows only
* No bank integration
* No cloud sync. Throw ScratchTrack.exe into a dropbox folder. There's your cloud sync. The data file is saved next to the exe.
* The importer is a limited. It works with the QIF exported from Chase bank.
* Reporting is dubious
* It looks like your grandpa's Windows app, because 1990 was when I last did GUI stuff professionally (shout out Micrografx).

Build with VS2022

Here's your documentation: https://youtu.be/UiiUf94v070?si=jQ4zf5lgE8r25imJ

Third party library is TinyXml2