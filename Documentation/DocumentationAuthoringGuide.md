---
title: Documentation Authoring Guide
description: Repeatable workflow for creating source-grounded, topic-organized Luma feature documentation.
slug: /documentation/authoring
category: Documentation
sidebar_position: 2
audience:
  - Documentation Engineers
  - Engine Programmers
status: in-progress
engine_version: "documentation convention; current working tree"
last_verified: 2026-12-09
---

# Documentation Authoring Guide

Use the [Material System documentation](MaterialSystem/README.md) as the
reference for multi-topic feature collections. Feature documentation should
scale by adding a topic page in an appropriately named folder, not by growing
one catch-all README.

## Standard feature layout

```text
Documentation/<Feature>/
  README.md
  01_Introduction/
  02_Architecture/
  03_<PrimaryEditorOrWorkflow>/
  04_<NextTopic>/
  ...
  Appendices/
  Visuals/
    ScreenshotManifest.md
    ScreenshotCaptureGuide.md
```

Use two-digit prefixes for ordered topic folders. Add folders only when a
topic warrants a distinct reference page; do not create empty sections just
to match another feature's count. Keep the root README as the collection
index and status page.

## New feature steps

1. Create a feature folder and copy
   [`FeatureSystemREADME.md`](./_templates/FeatureSystemREADME.md) to
   `README.md`.
2. Inventory the implementation and tests before writing claims. Record the
   actual feature boundary, owning modules and known unsupported paths.
3. Split the material into topic pages using
   [`TopicPage.md`](./_templates/TopicPage.md). Start with introduction,
   architecture, actual editor workflow, runtime integration and
   troubleshooting where those areas exist.
4. Add appendices for asset formats, source indexes and coverage/test evidence
   when they improve navigation.
5. Create a visual manifest from
   [`VisualManifest.md`](./_templates/VisualManifest.md) and a capture guide.
   Give every placeholder a unique ID and mark it pending until a real capture
   exists.
6. Add the collection to [`Documentation/README.md`](README.md) and update
   `docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md` if capability, maturity,
   dependencies, blockers or verification changed.
7. Check relative links and whitespace. Run the smallest relevant test or
   build and record the exact command/result; do not imply that source
   inspection or registration proves end-to-end behavior.

## Page metadata

Every page should have frontmatter for `title`, `description`, `slug`,
`category`, `sidebar_position`, `audience`, `status`, `engine_version` and
`last_verified`. Use `source-confirmed`, `partial`, `unverified` or
`in-progress` precisely. When the checkout is dirty or not pinned, say so
instead of attributing findings to a commit that does not contain them.

## Evidence and writing rules

- Describe the code in this repository, not a feature set borrowed from
  another engine.
- Separate serialized/editor-visible state from behavior that reaches runtime.
- Link related topic pages, source files and focused tests.
- Keep known limitations near the relevant workflow and in the root status.
- Do not write a tutorial as verified until someone has performed it and
  recorded the result.
- Do not create mock screenshots; a screenshot placeholder is a capture
  request only.
