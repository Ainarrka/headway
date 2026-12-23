# Accounts and messages

Accounts are optional and run on [Firebase](https://firebase.google.com/) (Authentication and Cloud Firestore, free Spark plan). Without `app-src/firebase-config.json` the app is built without accounts and keeps everything on the device.

## Setup

1. Create a Firebase project.
2. Authentication, Sign-in method: enable **Email/Password**.
3. Firestore: create a database in production mode, for example in `eur3`.
4. Firestore, Rules: paste [`firestore.rules`](firestore.rules) and publish.
5. Project settings, Your apps: add a web app and save its `firebaseConfig` as JSON in `app-src/firebase-config.json`. These values are public by design, access is protected by the rules.
6. Run `python3 app-src/build.py`.

## What is stored

| Path | Contents | Who can read it |
| --- | --- | --- |
| `users/{uid}` | name, settings, contact number, own phrases, typing suggestions | only that person |
| `rooms/{uid}` | who is connected to this person | the members |
| `rooms/{uid}/messages` | messages and SOS | the members |
| `invites/{code}` | one-time code, valid for 24 hours | a signed-in user who knows the code |

Words that were only spoken aloud are not sent. The conversation log and measurement results stay on the device. Signing out removes the account's data from the device. Deleting the account removes its profile and its own conversation from the server.

## Limits

- There are no push notifications yet: a message or an SOS shows only while HeadWay is open on the other phone. In an emergency, call.
- One helper account can be connected to one person, and one person can have up to five helpers.

## Try it locally

`npx firebase-tools emulators:start --project demo-headway --only auth,firestore` starts test servers. Use a config with `"projectId": "demo-headway"`, `"apiKey": "demo"` and `"emulators": {"auth": "127.0.0.1:9099", "firestore": "127.0.0.1:8080"}`.
