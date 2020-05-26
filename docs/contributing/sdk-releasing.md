# Making a new SDK release

This guide shows how to make a new Perfetto SDK release.

1. Decide the version number for the new release (vX.Y). In general minor
   releases should increment the minor version number (Y) while larger,
   possibly incompatible changes should be reflected in the major version
   number (X).

2. Check out the code:

```sh
$ git clone https://android.googlesource.com/platform/external/perfetto
$ cd perfetto
```

3. Check out the release branch and merge in the desired revision for the new
   release, resolving any conflicts you may encounter. Note that the "x"
   below refers to the 4.x series of releases and not something you should
   replace with the new version.

```sh
$ git checkout -b releases/v4.x origin/releases/v4.x
$ git merge <sha1>
```

4. Check that the release branch is in sync with the chosen revision. The
   following command should only show changes under the `sdk/` directory.

```sh
$ git diff --stat <sha1>..
 sdk/perfetto.cc | ...
 sdk/perfetto.h  | ...
```

5. Generate and commit the amalgamated source files:

```sh
$ tools/gen_amalgamated --output sdk/perfetto
$ git add sdk/perfetto.{cc,h}
$ git commit -m "Amalgamated source for vX.Y"
```

6. Check that the [SDK example
   code](https://github.com/skyostil/perfetto-sdk-example) works with the new
   release.

```sh
$ git clone https://github.com/skyostil/perfetto-sdk-example /tmp/perfetto-sdk-example
$ cp -r sdk/ /tmp/perfetto-sdk-example/perfetto
$ pushd /tmp/perfetto-sdk-example
$ cmake -B build
$ cmake --build build
$ popd
```

7. Tag and push the new release ("X.Y" being the new release you're making):

```sh
$ git tag -m "Perfetto vX.Y" vX.Y
$ git push -u origin releases/v4.x
$ git push origin vX.Y
```

8. Roll the SDK example code to the new release:

```sh
$ pushd /tmp/perfetto-sdk-example
$ rm -rf perfetto/sdk
$ git submodule update --init --recursive
$ cd perfetto
$ git checkout vX.Y
$ cd ..
$ git add perfetto
$ git commit -m "Roll to perfetto vX.Y"
$ git push
$ popd
```

9. Update [the documentation](../instrumentation/tracing-sdk.md) to point to the
   latest release.

Phew, you're done!
