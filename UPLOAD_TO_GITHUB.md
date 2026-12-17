# Publishing the source

1. Extract the archive and open its inner PortalRTX-FrameWarp-GitHub folder.
2. Review README.md, BUILDING.md, the source provenance and third-party notices.
   Choose a license for your own contributions. Consider a private repository
   while reconciling upstream revisions and reviewing redistribution terms.
3. Create an empty repository on GitHub named e.g. PortalRTX-FrameWarp.
4. From this folder, initialize and upload the source:

```sh
git init -b main
git add .
git status --short
git commit -m "Initial Frame Warp source snapshot (Alpha50 and Alpha51)"
git tag alpha50-source-snapshot
git remote add origin https://github.com/YOUR-USERNAME/PortalRTX-FrameWarp.git
git push -u origin main
git push origin alpha50-source-snapshot
```

Replace YOUR-USERNAME with your GitHub account name. The tag marks this
curated source snapshot (including the Alpha50 stable and Alpha51 experimental
folders), not a certified native binary build. Keep the original Alpha50
release archive backed up outside this repository. Never commit user logs,
game files, built DLLs, installation journals or credentials.

Alternatively create a repo on github.com and use Add file → Upload files to
upload the contents of this extracted folder (including hidden .gitignore and
.gitattributes). Do not upload the ZIP as the only repository file if you want
viewable, editable source.
