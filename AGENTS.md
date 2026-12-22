# PowerFinger rebuild

Build from [SPEC.md](SPEC.md). [PROPOSAL.md](PROPOSAL.md) records why the design is what it is.

- **Clean rebuild.** Never open, search or copy from the earlier project at `~/apps/powerfinger`, its GitHub or Codeberg copies, or its notes. Upstream Zephyr and part datasheets are fine.
- **One step at a time.** Follow the steps in SPEC.md in order. Make nothing for a later step, including circuit boards, CAD and documents.
- **Measured means measured.** A hardware number counts as proven only when it was taken from a real part. Label everything else as an estimate.
- **Spec first.** If the spec is wrong or silent, fix SPEC.md in the same commit and say so.
- **Few documents.** Don't add design documents. Put lasting facts in SPEC.md.
- **Test.** Run `make -C core` after any change to `core/`, and `make -C laptop test` after any change to either folder. Both must pass with no warnings. Neither touches the person's mouse. `make -C laptop real-mouse` takes their real cursor, so never run it without asking first.
