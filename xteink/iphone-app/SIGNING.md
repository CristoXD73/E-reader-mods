# Signing and installing on the iPhone 16 Pro Max

This cloud Mac can compile the app. Installing it on your iPhone needs your Apple Developer account. Nothing here invents certificates, keys, or team IDs.

Bundle ID used by the project: `app.xteink.companion`. Change it in `ios/project.yml` if that ID is already taken in your account, then run `./scripts/build.sh` again.

## What you need to provide

1. **Apple Developer Team ID**  
   developer.apple.com → Membership details. A 10-character ID.

2. **A Mac that can sign**, or this environment after you add signing assets. You do not have a Mac at home; TestFlight is the practical path.

3. **For TestFlight (recommended)**  
   - App Store Connect app record with the bundle ID above  
   - App Store Connect API key: Users and Access → Integrations → App Store Connect API → generate a key with App Manager access  
   - You will get a `.p8` file, a Key ID, and an Issuer ID  
   - Keep the `.p8` off this repo. Put it in a secrets store when you are ready to upload.

4. **For ad hoc install from Windows**  
   - iPhone UDID (Finder/Apple Devices, or Xcode Devices on a Mac)  
   - Development or ad hoc provisioning profile that includes that UDID  
   - A signed `.ipa`  
   - A Windows installer such as Sideloadly, using your Apple ID

5. **Optional later**  
   - Distribution certificate if you export manually instead of automatic signing

## Environment variables

The upload script reads credentials from the environment. Do not commit them.

| Variable | Purpose |
| --- | --- |
| `DEVELOPMENT_TEAM` | Apple Developer Team ID |
| `ASC_KEY_ID` | App Store Connect API Key ID |
| `ASC_ISSUER_ID` | App Store Connect Issuer ID |
| `ASC_PRIVATE_KEY` | Contents of the `.p8` key. Line breaks may be missing; the script rebuilds a PEM |
| `ASC_KEY_PATH` | Optional path to a `.p8` file, used when `ASC_PRIVATE_KEY` is unset |
| `ASC_APP_ID` | Optional App Store Connect Apple ID of the app |
| `ASC_BUNDLE_ID` | Optional bundle ID. Defaults to `app.xteink.companion` |
| `ASC_PROFILE_NAME` | Optional App Store profile name for manual export. Defaults to `Xteink Companion App Store` |

The script writes the rebuilt key to a temporary directory with mode `600`, then deletes that directory when it finishes. It never prints the key.

## Upload a TestFlight build

```sh
export DEVELOPMENT_TEAM=YOURTEAMID
export ASC_KEY_ID=YOURKEYID
export ASC_ISSUER_ID=YOURISSUERID
# ASC_PRIVATE_KEY should already be in the environment
./scripts/upload-testflight.sh
```

The script:

1. Rebuilds the API key PEM if needed  
2. Regenerates the Xcode project  
3. Archives a Release iPhone build with automatic signing and `-allowProvisioningUpdates`  
4. Exports an App Store Connect IPA  
5. Validates the IPA  
6. Uploads it with `altool`

It does not submit the build for App Store review or external TestFlight review.

If automatic export fails because this Mac cannot use cloud-managed distribution certificates, the script retries with a local **iPhone Distribution** identity and the App Store profile named in `ASC_PROFILE_NAME`. Create those assets if they are missing. Do not revoke or delete existing certificates or profiles.

After upload, wait until App Store Connect finishes processing, then add the build to an internal TestFlight group so the account holder can install it.

## Reader discovery on iPhone

On iOS, UDP broadcast needs Apple's multicast networking entitlement. This app is not signed with that entitlement. Discovery therefore:

1. Tries the address typed under **Link**  
2. Tries `192.168.0.19`  
3. Unicast-scans the local `/24`  
4. Tries UDP broadcast last, which still helps on Mac

A typed address remains available if the reader is on another subnet.

## Build a signed archive by hand

On a Mac with your team signed in to Xcode:

```sh
export DEVELOPMENT_TEAM=YOURTEAMID
./scripts/archive.sh
```

Then export an IPA and upload it to App Store Connect, or use Xcode Organizer → Distribute App → TestFlight.

With an App Store Connect API key, upload looks like this (fill in your own values; do not paste the key into chat):

```sh
xcrun altool --upload-app -f Xteink.ipa -t ios \
  --apiKey YOUR_KEY_ID --apiIssuer YOUR_ISSUER_ID
```

The `.p8` file must be in `~/.appstoreconnect/private_keys/AuthKey_YOUR_KEY_ID.p8` or `./private_keys/`.

## After TestFlight

1. Install TestFlight on the iPhone 16 Pro Max  
2. Accept the invite for Xteink Companion  
3. Open the app. Demo mode works immediately  
4. On a real iPhone, import the reader's link key under Link

## What this environment cannot do alone

- Upload to TestFlight without your API key  
- Install on the physical iPhone without a signed build and a trust path (TestFlight or ad hoc)

## Secrets

Never commit `link.key`, Find My `private.key`, Apple credentials, `.p8` files, distribution private keys, or provisioning profiles.
