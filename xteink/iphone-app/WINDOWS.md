# Working on the iPhone app from a Windows PC

Apple's build tools run only on a Mac. The app is changed on the PC, and a Mac at GitHub builds it (free for a public repo).

1. Change the files in `ios/Xteink`.
2. Commit and push: `python tools/iphone.py "What changed"` from the `iphone-app` folder.
3. GitHub builds the app, opens it on a virtual iPhone and takes a picture. The script waits and says whether it worked, with the errors if not. The picture is on the page of that run, under Artifacts.

## TestFlight

Raise `CURRENT_PROJECT_VERSION` of the target `Xteink` in `ios/project.yml` first: TestFlight takes each number once.

On GitHub: Actions, iPhone app, Run workflow, tick "Send it to TestFlight". It never goes to App Store review.

This needs four secrets, once (repo Settings, Secrets and variables, Actions). Only the owner of the Apple account puts them in; they never go into a file or a chat:

| Name | What |
| --- | --- |
| `DEVELOPMENT_TEAM` | Apple Team ID, 10 characters |
| `ASC_KEY_ID` | Key ID of the App Store Connect API key |
| `ASC_ISSUER_ID` | Issuer ID, on the same page |
| `ASC_PRIVATE_KEY` | The whole text of the `.p8` file |

A key with the Admin role can make the signing certificate at Apple by itself.
