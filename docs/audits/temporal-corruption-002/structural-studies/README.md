# Matched structural studies

Experimental / Draft / HOLD. CPU canonical pixels; diagnostic studies, not selected final works.
Two original integer-generated source families, 320x208, root seed 0123456789abcdef.
All twenty attempted conditions are retained. Each render was repeated three times with exact pixel identity agreement.
The C++ probe is tests/reference/temporal_corruption_structural_probe.cpp.
Contact sheets are presentation layouts; individual PNG files preserve all canonical RGBA bytes.

| Source | Condition | Render ms (all three) | Peak pixel bytes | Output identity |
| --- | --- | --- | --- | --- |
| geometry-gradient | 00-source | 0.532/0.118/0.111 | 798720 | e99bb408c4e4505ae90bad4045e3fc46c01e2597f81a043b9ebc3ac765762a9b |
| geometry-gradient | 01-address-fold | 6.023/5.489/5.315 | 799076 | fcf29f100ba8927004d876b94bd1a1ed0e1cf2ea9ab0657f573abc9171c993ea |
| geometry-gradient | 02-address-carry | 5.595/6.839/5.749 | 799076 | 31ed4f8f1a3b76ad0d61ac94bb444fe6b397aabf028c7c0ec6e35adbd368c67a |
| geometry-gradient | 03-address-gated | 5.662/5.949/5.738 | 799076 | 9f9e608515f88d49734d01d69416085ab80848907cbce66890f8d4ed8bb7551f |
| geometry-gradient | 04-bits-31 | 14.523/13.382/13.103 | 798720 | f3711c79ed6a987e674a027900ff1bd833d315f6faa6372ae98fb1c657a2d572 |
| geometry-gradient | 05-bits-112 | 7.503/8.076/7.724 | 798720 | 8a3afa5313d1dd1834892c7f1359f2cf55535dafd3c324c933ad0cac038deaf6 |
| geometry-gradient | 06-bits-224 | 7.555/9.448/8.571 | 798720 | 4af005e92df777bf272d56b6183e14560a7d8e875f79195d86af288851ea56f4 |
| geometry-gradient | 07-erasure-72 | 2.244/2.222/1.609 | 799440 | 2480079ee325437c87b1584ebb4d2e61ccd5b8f0126ce643a48c168dd670d08c |
| geometry-gradient | 08-erasure-144 | 3.325/3.200/2.869 | 799440 | b1e6f984832efabeaab0ca2eae11acbcdcd31a1ca845ddf189915e23031ee7b8 |
| geometry-gradient | 09-erasure-parity | 3.393/3.065/2.630 | 799440 | b804afccd7b94733a88620ae4bab81f7551e3ae526378d29260893921552450b |
| architecture | 00-source | 0.059/0.096/0.009 | 798720 | 7fc753a137750c5a51edc9172b11392229c54fa4ebac138ff42189dfe0af6531 |
| architecture | 01-address-fold | 5.721/8.035/7.396 | 799076 | 4687252c234a634932e67f10324d0a35105d0ed8f7e59c057239c88e0d74e9a7 |
| architecture | 02-address-carry | 11.504/6.369/5.961 | 799076 | 041a787f9f9830b425da3e9a64b20e18d438b0ac5b251c32a31a42a7e3c94384 |
| architecture | 03-address-gated | 8.730/5.912/5.781 | 799076 | 73344ea8b7c024f6c7ed7ea7df722cd9cee9b62db6f20c9702faf6e5f4646195 |
| architecture | 04-bits-31 | 13.998/13.349/13.885 | 798720 | dd669081c6c23c4ff53c620678a301aa94a94d051a0a4c84024049ae825b7f2f |
| architecture | 05-bits-112 | 7.683/11.226/8.324 | 798720 | ff1664a45ef06e5e7afcddb7e7ef73883cddbbb91033d3c2ec5c4d146c2bd6b8 |
| architecture | 06-bits-224 | 9.249/8.907/8.131 | 798720 | d0d5e5fd41db1438635d07ed706697e7288f54afd29e009e0ad6e3be599283ac |
| architecture | 07-erasure-72 | 1.672/1.823/1.457 | 799440 | 1b6620e14c351a2568eaf6868785f8b2784408defd3c34452bb939c80d9c18ac |
| architecture | 08-erasure-144 | 3.256/2.916/2.679 | 799440 | fe27cbb4f33707c428fab4f1cf6dba8dc713efdfbbf1da8464e374a3386d291c |
| architecture | 09-erasure-parity | 3.149/2.691/2.700 | 799440 | 80a437fbccc038c6bfbc53143ac89ecb456d052389addf551a155069e0819c3a |
