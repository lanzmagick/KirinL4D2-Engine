# Third-party dependency: cgltf

- Upstream: https://github.com/jkuhlmann/cgltf
- Pinned release: v1.15
- License: MIT (see LICENSE)

The model inspector calls cgltf_validate() before traversing parsed metadata. It never loads external buffers and does not call accessor unpack helpers. Keep the parser pinned until dependency review and security regression tests pass.
