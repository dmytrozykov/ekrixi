# Releasing for macOS

`scripts/package_macos.sh` builds a preset, then signs, notarizes and zips
`ekrixi.app` so it runs on other Macs. The build is for the host architecture
only (Apple Silicon builds do not run on Intel Macs). The app requires the build machine's
major macOS version or later.

## One-time setup

1. Join the Apple Developer Program and create a **Developer ID Application**
   certificate: Xcode > Settings > Accounts > your team > Manage Certificates >
   **+**. It usually needs the Account Holder role. "Apple Development"
   certificates cannot be used for distribution.
2. Find the certificate's full name, which ends in the team ID:

   ```sh
   security find-identity -v -p codesigning | grep "Developer ID Application"
   ```

3. Create an app-specific password at
   [account.apple.com](https://account.apple.com) and save it in the keychain
   (the command prompts for it):

   ```sh
   xcrun notarytool store-credentials ekrixi --apple-id YOUR_APPLE_ID --team-id TEAMID
   ```

## Each release

From a fresh clone, first run the submodule and vcpkg bootstrap commands under
[Build](../README.md#build). Then:

```sh
SIGN_IDENTITY="Developer ID Application: NAME (TEAMID)" scripts/package_macos.sh
```

Send `build/ship/ekrixi.zip`. The recipient unzips it and opens `ekrixi.app`.

The preset defaults to `ship`. For an optimized build with debug info and the
debug overlay, pass `relwithdebinfo`, which writes
`build/relwithdebinfo/ekrixi.zip`:

```sh
SIGN_IDENTITY="Developer ID Application: NAME (TEAMID)" \
    scripts/package_macos.sh relwithdebinfo
```

- The version comes from `project()` in `CMakeLists.txt`.
- `BUNDLE_ID` overrides the default `com.ekrixi.game`; `NOTARY_PROFILE`
  overrides the credentials name `ekrixi`.
- If Apple rejects the submission, stapling fails. Read the reason with
  `xcrun notarytool log <submission-id> --keychain-profile ekrixi`.
