# UMP45 preview assets

Original MW2 UMP45 viewmodel body, normals, UVs and base color texture, prepared
from the supplied game installation with OpenAssetTools and
`iw4x-mod-catalogue/tools/prepare_weapon_preview.py`.

Only the base weapon body is retained. Hidden attachment surfaces, animation,
skin data and unrelated materials are removed. These assets belong to their
original game rights holders; the launcher source license does not grant rights
to redistribute them. Review asset permissions before publishing a release.

The preview is embedded in the launcher and works without an installed copy of
the game or an exporter. The camo uses the original UVs, color-map alpha coverage
and the material's 2.4 detail scale. Lighting is a launcher approximation.

The original `lp_fog_r0c0d0n0s0_sm3` pixel shader was disassembled to verify the
paint blend: `base.rgb + (detail.rgb - 0.5) * base.a`. Alpha zero preserves
unpainted metal, partial alpha blends the detail, and alpha one uses the full
detail contribution. The earlier multiplicative tint was incorrect.
