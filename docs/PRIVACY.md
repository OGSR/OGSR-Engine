# Privacy policy: OGSR PR build uploader

*Written by Claude Opus 5.5. Last updated 2026-12-13.*

This policy covers the Google OAuth app used by the GitHub Actions workflow `.github/workflows/pr-build-drive.yml` of the OGSR-Engine-Dlssg-Pip-scopes project.

## What the app does

The workflow uploads the engine build archives produced by the project's CI for each pull request to a Google Drive folder, creates a share link for that folder, and deletes the folder when the pull request closes.

## Data accessed

- The app requests only the `https://www.googleapis.com/auth/drive.file` scope. It can see and change only the files and folders it created itself. It cannot read, list or change any other file in the Drive.
- The only Drive account it is authorised for is the project maintainer's own account.

## Data collected and shared

- The app collects no personal data, has no users other than the maintainer, and has no analytics or tracking.
- The uploaded files are open-source build outputs of this repository. They are shared through an "anyone with the link" Drive link, which is posted in the pull request on GitHub.
- No data is sold or given to third parties. The OAuth credentials are stored only as encrypted GitHub Actions secrets of the repository.

## Retention and removal

Each pull request's folder holds only its latest build and is deleted when the pull request is closed or merged. Access can be revoked at any time at https://myaccount.google.com/permissions.

## Contact

Open an issue at https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/issues.
