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

The key must have the Admin role: with App Manager the export stops at "Cloud signing permission error".

## Apple builds it (Xcode Cloud)

The Apple membership includes 25 hours a month. App Store Connect, Xcode Cloud, Xteink, Start Build, workflow Default, branch main. It archives the app and gives it to the internal testers. It starts by hand only, and it numbers the builds itself (from 20 on), so nothing has to be raised in project.yml. It uses the committed Xteink.xcodeproj: after adding or removing files, make it again with xcodegen on a Mac.

The check on GitHub also swipes: `ios/XteinkSwipes/SwipeTest.swift` moves a finger through the apps and the pictures on a virtual iPhone. It is not part of the app and does not go to TestFlight.
