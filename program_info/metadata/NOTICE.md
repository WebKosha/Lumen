# Bundled component descriptions

These small factual component descriptions pin the authlib-injector and Loki
versions used by this Lumen development build (2026-12-29). Only the descriptions
are embedded; JARs are downloaded from the respective maintainers' GitHub releases.
Their licenses remain the responsibility of those projects.

- https://github.com/yushijinhun/authlib-injector
- https://github.com/unmojang/Loki

Artifact coordinates, sizes, digests and release dates were checked against the
Freesm 3.1.0 metadata snapshot during migration. Both artifact sizes and SHA-1
digests were also verified against the actual authors' GitHub release files,
without executing them. No Freesm metadata/download URL
is used at runtime. These component snapshots are not an app updater and are not
refreshed silently. Update them deliberately when updating Lumen.

Native Ely.by authlib patching was backed by the old distribution's download
mirror. With the standard Lumen metadata service, the existing authlib-injector
fallback is used instead; an explicit custom metadata URL still takes priority.
