# 0011 Downloads: GitHub releases, a static page, one package for all Macs

**Status:** proposed, January 2027, at the owner's request for a website from which players download the right version

**Context.** Packages existed only as results of a CI run: kept for seven days, for people with a GitHub account, and not for Intel Macs.

**Decision.**

| Question | Answer |
| --- | --- |
| Where are the files | On the releases page of this repository. Free, and the address of a version never changes |
| Where is the page | GitHub Pages, from `website/`. Plain HTML with its own fonts; it loads nothing from elsewhere and counts nobody |
| Who publishes | The owner, by starting the workflow with a version number. No push and no merge publishes anything |
| How is the right package chosen | By the system that the browser names. Both buttons are always there, in case it is wrong |
| Apple silicon or Intel | One package with both. Safari calls every Mac an Intel Mac, so a page cannot choose, and players often do not know |
| Where does the version come from | The number given to the workflow, passed as `CIRCUIT_VERSION`. It is compiled in and names the package |

**Joining.** Each half is built and tested on its own kind of Mac, because the build handles one architecture at a time. Then `lipo` joins
the programs. The data comes from the Apple silicon build. The joined package is checked again; its Intel half runs there through Rosetta.

**Licence.** `LICENSE` forbade downloading and running Circuit, so nobody could have used the page. Section 3 now lets players download,
install and play published versions, and share pictures. Everything else stays forbidden.

**Not solved.** The packages are not signed by Apple or Microsoft, so both systems warn at the first start, and the page explains what to
do. Signing needs the owner's paid accounts.

**Alternatives.** Uploading by hand: easy to get wrong, and it skips the tests. Publishing each merge to `main`: players would get
unfinished work. Compiling both architectures on one machine: Filament's package has no Intel libraries, and the Intel tests would not run on an
Intel processor. An installer or a shop: more accounts and cost, for a program that is one file to unpack.
