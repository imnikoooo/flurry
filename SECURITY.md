# Security & Bug Reports

If you find a security issue or vulnerability in Flurry, please report it privately instead of opening a public GitHub issue.

## Private Contact (SimpleX Chat)

You can message me directly with no account, phone number, or email required via SimpleX Chat:
- **SimpleX Contact Link:** [Connect on SimpleX Chat](https://smp15.simplex.im/a#1uZ6vmCK4zzhyAJfcYEdgnqQdK-i5e0fwdnMRbeNyVY)

## What to Include

- Which version of Flurry you are using (for example, `v1.2.1`)
- Steps to reproduce the issue or a short description of what happened

> Note: Flurry is a solo indie project maintained in spare time on a best-effort basis. Please do not rely on it for high-risk threat models.

---

## Verifying Downloads (SHA-256 Checksums)

Publishing SHA-256 checksums allows you to verify that your downloaded binary is byte-for-byte identical to the official release build and has not been tampered with or corrupted in transit.

### Flurry v1.2.1 (Windows x64)
- **`mini_installer.exe`**: `6F7B6146DA54D1365C1A38E69E690E5DBF79F61353F4943DF4D58C6E80295763`
- **`chrome.exe`**: `B5CD2DBEA5727AC2AA7B3DFD7356378CFEE88DB98953A32E98E7702D68592B00`
- **`chrome.dll`**: `A8E99CB0BD6260DE5A2AF3CCE2363974AD6E55C3B842B0D50D03B60B0FC8E60B`

Checksums are also attached to each GitHub Release as `SHA256SUMS.txt`.

### How to verify on Windows

Using **PowerShell**:
```powershell
Get-FileHash .\mini_installer.exe -Algorithm SHA256
```

Using **Command Prompt (`cmd`)**:
```bat
certutil -hashfile mini_installer.exe SHA256
```

Confirm that the printed hash matches `6F7B6146DA54D1365C1A38E69E690E5DBF79F61353F4943DF4D58C6E80295763` (case-insensitive).

## Privacy & Third-Party Architecture Notes
- **VirusTotal hash lookup** computes or reads the local SHA-256 digest (`virustotal.com/gui/file/<sha256>`) and never uploads user files automatically.
- **Release update checks** fetch plain-text `version.txt` on startup using `credentials: 'omit'` and `cache: 'no-store'`.
- **Browser profile detection** during first-run setup (`flurry://welcome`) stays 100% local and only runs after explicit user consent.
