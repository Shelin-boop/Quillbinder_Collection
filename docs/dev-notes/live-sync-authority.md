# Live Sync: who hosts (0.99.0, work package 6)

Files: `src/core/collab/{Membership,Authority,Election,Handover,Drafts}.*`. Design: sections 6.3 to 6.6 and 12 of the Live Sync
design; the suite is `ls6` (`docs/dev-notes/test-suites.md`).

- **Signatures** are `DeviceIdentity::sign/verify` (ECDSA P-256; the Ed25519 probe failed, see the notes of 0.99.0). A proof, a vote
  and a membership are signed over compact JSON (Qt writes object keys sorted, so the bytes are the same on every system).
  A member's public key is inside the membership, so a device can verify a host it never paired with; the id must equal the hash
  of the key.
- **Write before send**: every state change goes to `livesync/authority.json` (`safesave::writeFile`) before the message that depends
  on it. The old host stores RETIRED together with its proof and the lock table (`hoLocks`: a restarted old host must resend the
  same proof, whose digest covers the locks) before `HANDOVER_COMMIT`. A vote is stored before it is answered.
- **Epochs** only grow: a failed election is repeated with a higher epoch (a vote given to a candidate that never won cannot block
  the project); a target that is PREPARED promises its epoch (`highest`) even after it goes back to FOLLOWER, so no election can
  open the same epoch. A hand-over waits only for a fresh vote for another device (`Election::voteStands`, 0.116.0: up to 20 s), and no round
  begins while too few devices can be reached to give the votes it needs.
- **The main server** (0.116.0): a server that is the first in the order gets the hosting back as soon as it has everything, and holds a hand-over that the host signed in advance (`back`), for the case that the host is gone. See `live-sync.md`, the
  section of 2027-01-01. `Authority::hostFrom` is the one way to become the host without the other side (failover, and this proof); the proof is written before hosting starts (kill points `failover-persisted`, `back-persisted`).
- **Chain**: every device keeps the whole chain; steps identical to stored ones are not verified again. Verification is against the
  current membership, so a proof signed by a device that has since been removed does not verify (accepted limit).
- **A list that comes with a chain** (`onAuthority`, second audit AU-12): the chain is verified against the membership the device holds,
  never against the list in the same message; a newer list is taken only when the host of the verified chain or the current host signed it
  (when the chain does not verify, only the current host's list is tried, then the chain again: a hand-over to a device that only that
  list names). Since 0.116.0 a host between the last step that both chains have and the end of the verified one counts, too (`live-sync.md`, 2027-01-01). Pitfall: taking the list first let any member sign a list in which it may host and verify its own failover against it.
- **Split**: a host in the minority keeps hosting (decision). Two devices: the other takes over alone. A host that comes back after a
  crash is the host of its epoch until it hears the newer chain (peers send their chain on connect).
- **Reunion** (`Authority::adopt`): backup (backend), then drafts (`makeSplitDrafts`, id from project, fork, document and author, so a
  crash in the middle repeats safely), then the record is written, then hosting stops. If the drafts cannot be written nothing changes.
  Clients turn the commits of their ledger (`CommitLedger`: commits this device authored that the host confirmed) after the fork into
  drafts; a host reads its log (`authoredFromLog`). The service must feed the ledger from `ClientSession::eventApplied` (own commits)
  or `HostSession::committed`.
- **Not in this package**: the service's use of `HostingBackend`, the status window, the dialogs of the drafts, `PRESENCE` (the service
  calls `setPeerInSync`).
