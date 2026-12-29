# Review: <change>

Reviewer, base and head commit, platforms used:

- [ ] I reproduced the original problem or the claimed result myself
- [ ] The change stays within its task and allowed paths
- [ ] Units, frames, signs and ranges are right at every boundary
- [ ] Zero, negative, non-finite, missing and oversized input behave as documented
- [ ] Lifetimes and destruction order are correct; nothing allocates in the simulation step
- [ ] Tests fail without the change and their tolerances are justified
- [ ] Dependency direction holds; no graphics or platform types leak out of `engine/`
- [ ] Documents match the code

**Findings**, most serious first. For each: file and line, how to trigger it, expected and actual behaviour, suggested fix.

**Not checked:**

**Recommendation:** approve, approve after fixes, or rework, with the reason.
