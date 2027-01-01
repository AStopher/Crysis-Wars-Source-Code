# HTTPS map downloads

The client GameDll accepts a direct HTTPS URL supplied by the server's existing `net_mapDownloadURL` setting. For example, a server hosting a map called Island could use

```text
net_mapDownloadURL https://maps.example.org/levels/island.zip
```

The URL must return the ZIP itself. A web page, login form or file-sharing preview will fail. Keep the map name and ruleset in the archive consistent with the server. A server running `multiplayer/ps/island` needs a ZIP with `multiplayer/ps/island/level.pak` and the other files from that export at their usual locations. Run the [map review](MapCompatibility.md) before publishing the archive. Keep server and client map files identical.

## What changes on a client

* Install the matching rebuilt client DLL. A server-side mod alone cannot change the downloader in an older client. The SDK uses Windows WinHTTP for HTTPS map transfers, independently of the legacy network service. Existing HTTP map downloads and the patch downloader retain the engine transport.
* The player still chooses whether to download. The prompt and progress UI show the origin. Use ASCII URLs, percent-encode UTF-8 where needed and avoid embedded credentials. Query parameters are supported. Treat the URL sent by a server as public.
* The [WinHTTP request](https://learn.microsoft.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpopenrequest) uses Windows certificate and host checks. [Request options](https://learn.microsoft.com/en-us/windows/win32/winhttp/option-flags) disable automatic authentication and cookies and disallow a redirect to HTTP. Use a valid certificate for the hostname and a CA trusted by the client. No fallback to HTTP occurs after an HTTPS error.
* The worker streams the response to a new file under the user's `Downloads/Levels` directory. The main thread updates progress, dispatches completion, extracts through CryPak and rescans the catalogue. Transfers without a known length show completion at the end. Cancellation detaches the listener immediately. An outstanding network operation may need to finish or time out before its file disappears.
* Consent applies to the advertised URL, map, server address, port and level checksum. A new offer retires the earlier transfer. If the stored selection changes during extraction or catalogue rescan, the menu abandons the reconnect. A retry uses the original selection. Cancelling or declining clears it only if that selection is still current.
* The rescan must find the requested level. When the server advertises a nonzero checksum, the client asks the engine to calculate the installed map's checksum after the rescan and requires an exact match before reconnecting. The retail engine clears its cached checksum during a rescan. A server that omits the checksum requires only a matching catalogue entry.

## Package limits

Use one standard ZIP, stored or deflated, up to 1 GiB compressed, 2 GiB total declared contents and 30,000 entries. Use ASCII file names and paths of up to 255 bytes. ZIP64, encryption, links, alternate path records, ambiguous names, duplicate paths, common executable extensions and files outside the requested multiplayer level are rejected. The SDK reads the outer ZIP's central directory and local headers. CryPak still performs the actual extraction.

TLS protects the transfer to the selected host. It cannot establish that a map's contents are safe. This check does not execute, inspect or sanitize embedded game logic. Use trusted maps and test new versions in a separate installation. Extraction can modify an installed level, so keep a known working copy for rollback.

The Linux x64 port uses libcurl 7.85 or later with a TLS backend and CA trust store. Compile with the target libcurl development headers and link the game module with `-lcurl`. The Linux downloader verifies the certificate and hostname, permits only HTTPS redirects, and requests an exclusive temporary file in the levels directory.

## Verify a build

From the repository root in PowerShell 7, after an x64 Profile build, run

```powershell
$tests = '.\BinTemp\x64\Profile\Tests\SDKTests.exe'
& $tests
.\Tests\Test-MapTls.ps1 -Tests $tests
& $tests --archive .\island.zip multiplayer/ps/island
```

The first command tests archive validation and the post-install handoff with an in-memory level catalogue, including a selection change during rescan. The second runs temporary loopback TLS peers. It checks certificate rejection, cancellation during a pending request, starting a replacement and temporary-file cleanup. The third checks an on-disk archive against the requested level key.

For an optional live check, set `CRYSIS_TEST_MAP_URL` to the HTTPS URL of the same public ZIP and run

```powershell
& $tests --https-map .\island.zip multiplayer/ps/island
```

The test downloads once, compares every byte to the local reference and checks temporary file cleanup. It does not extract the archive or launch the engine. Keep secrets out of test URLs and logs.

Finally use a clean game installation to try a missing map and a version mismatch. Check consent, cancellation mid-transfer, retry, extraction, rescan and reconnect. Test an invalid certificate and wrong level name and confirm the client stays disconnected. Also retest a legacy HTTP map and a normal join with the map already installed.
