// outfit categories by wardrobe section, read statically from the Leonida menu's table (L 0x81780; labels L 0x83FC0)
// sections: 0 hair, 1 face, 2 head accessories, 3 tops, 4 bottoms, 5 feet, 6 accessories, 7 tattoos, 8 body hair, 9 effects
struct cat_def { uint32_t cat; uint8_t sec; };
static const struct cat_def CATS[] = {
    {0x006FABE3u, 7}, /* Category 006FABE3 */
    {0x012A53DEu, 7}, /* Leg Sleeve Right */
    {0x01FE84EEu, 1}, /* Stubble Colour */
    {0x0242A48Fu, 1}, /* Category 0242A48F */
    {0x04D172F6u, 7}, /* Category 04D172F6 */
    {0x06D110D0u, 9}, /* Gore Right Forearm */
    {0x082CAE2Bu, 7}, /* Face Ear Right Lower */
    {0x089B9D09u, 7}, /* Arm Sleeve Right */
    {0x0C401BC2u, 7}, /* Back Lower */
    {0x0D1F1B4Du, 7}, /* Back Full */
    {0x0D9B4BC4u, 7}, /* Back Centre */
    {0x0F327CC6u, 1}, /* Piercing Lip */
    {0x0FE62D1Bu, 7}, /* Collar Right */
    {0x12926679u, 7}, /* Neck Centre */
    {0x129C4311u, 1}, /* Stubble */
    {0x13090C0Cu, 7}, /* Back Upper */
    {0x13CF4B00u, 8}, /* Armpit Hair */
    {0x1509EAFFu, 7}, /* Hand Left */
    {0x1527E13Cu, 7}, /* Hand Knuckles Left */
    {0x16AF092Eu, 7}, /* Chest Left */
    {0x17C09418u, 7}, /* Arm Upper Right Back */
    {0x17CAFAC2u, 7}, /* Hip Right */
    {0x181208F8u, 9}, /* Gore Left Foot */
    {0x18C93ACDu, 7}, /* Category 18C93ACD */
    {0x192E2C0Bu, 6}, /* Bracelet Left */
    {0x1A19EE85u, 1}, /* Mustaches */
    {0x1A6F9D53u, 8}, /* Body Hair Colour */
    {0x1B2AE76Cu, 6}, /* Piercings */
    {0x1B3E549Cu, 3}, /* Shirts */
    {0x1D4C528Au, 4}, /* Pants */
    {0x1F1E163Bu, 7}, /* Stomach Left */
    {0x1F5890A9u, 7}, /* Hip Left */
    {0x1FA32872u, 3}, /* Swimsuits */
    {0x23858DCEu, 3}, /* Armor Arm */
    {0x24235CA1u, 7}, /* Category 24235CA1 */
    {0x24F902A2u, 7}, /* Face Ear Left Front */
    {0x25584DB6u, 6}, /* Camera */
    {0x256A3A62u, 7}, /* Category 256A3A62 */
    {0x25C3FBE2u, 7}, /* Back Lower Centre */
    {0x28286D14u, 7}, /* Chest Centre */
    {0x284F1925u, 6}, /* Necklaces */
    {0x2B32474Fu, 7}, /* Back Middle */
    {0x2C41AFF1u, 6}, /* Category 2C41AFF1 */
    {0x2E3FF261u, 7}, /* Arm Sleeve Left */
    {0x2EEDCE35u, 7}, /* Category 2EEDCE35 */
    {0x2EFC9CDCu, 7}, /* Back Upper Left */
    {0x302A6AD5u, 7}, /* Ribs Right */
    {0x30A19102u, 6}, /* Category 30A19102 */
    {0x312FA0F1u, 7}, /* Body Lower */
    {0x34596CE1u, 3}, /* Base Tops */
    {0x34C17B7Eu, 6}, /* Category 34C17B7E */
    {0x36F78B53u, 6}, /* Bag Straps */
    {0x375CD11Au, 7}, /* Face Ear Left Lower */
    {0x37ADE687u, 7}, /* Face Cheekbone Right */
    {0x399A9C28u, 7}, /* Stomach */
    {0x399FB475u, 7}, /* Neck Right */
    {0x3A344DD0u, 7}, /* Wrist Left Back */
    {0x3D1D8833u, 9}, /* Gore Head */
    {0x3E31B83Cu, 7}, /* Collar Centre */
    {0x3F50F104u, 3}, /* Tank Tops */
    {0x3F69BB8Eu, 6}, /* Category 3F69BB8E */
    {0x3F7F3587u, 6}, /* Badges */
    {0x40520CCDu, 7}, /* Leg Knee Right Back */
    {0x413DA039u, 7}, /* Leg Lower Left */
    {0x4214A25Du, 7}, /* Leg Sleeve Right Left */
    {0x42266C96u, 7}, /* Collar Full */
    {0x424F80A0u, 1}, /* Makeup Eyeliner */
    {0x435C1AA9u, 1}, /* Beard Colour */
    {0x44D2709Fu, 1}, /* Beards */
    {0x44EB5200u, 7}, /* Neck Left */
    {0x457FE97Fu, 9}, /* Category 457FE97F */
    {0x47A5D9DBu, 7}, /* Leg Knee Right Left */
    {0x485EE834u, 3}, /* Vests */
    {0x4A151301u, 7}, /* Arm Lower Right Back */
    {0x4AC1B72Au, 7}, /* Category 4AC1B72A */
    {0x4C328051u, 7}, /* Category 4C328051 */
    {0x4D3D6D0Du, 9}, /* Category 4D3D6D0D */
    {0x4E347DC1u, 4}, /* Base Bottoms */
    {0x4F5CFFDCu, 7}, /* Category 4F5CFFDC */
    {0x509345D4u, 7}, /* Leg Lower Right */
    {0x50C96F0Au, 7}, /* Arm Elbow Right Back */
    {0x50FA3613u, 6}, /* Wigs */
    {0x51E00D73u, 7}, /* Category 51E00D73 */
    {0x533A38D4u, 7}, /* Category 533A38D4 */
    {0x5438003Cu, 2}, /* Hair Accessories */
    {0x5492BEDAu, 9}, /* Category 5492BEDA */
    {0x57989F8Au, 7}, /* Category 57989F8A */
    {0x5939FFE0u, 7}, /* Category 5939FFE0 */
    {0x5969339Cu, 7}, /* Collar Left */
    {0x596DBAB8u, 3}, /* Costume */
    {0x5A0F0F72u, 1}, /* Chin */
    {0x5A52CDB7u, 7}, /* Category 5A52CDB7 */
    {0x5AE6B7F8u, 6}, /* Category 5AE6B7F8 */
    {0x5C2426FAu, 1}, /* Piercing Brow Right */
    {0x5C4ADAC3u, 7}, /* Arm Lower Right Left */
    {0x5CFB929Bu, 7}, /* Stomach Centre */
    {0x5FC29285u, 2}, /* Neckwear */
    {0x60B531C3u, 7}, /* Category 60B531C3 */
    {0x62835DE4u, 6}, /* Category 62835DE4 */
    {0x637BC818u, 1}, /* Category 637BC818 */
    {0x63E686B7u, 7}, /* Leg Upper Left Front */
    {0x6594D21Du, 7}, /* Leg Lower Left Back */
    {0x65CDC12Bu, 7}, /* Wrist Right Back */
    {0x66DFDB06u, 7}, /* Leg Upper Left */
    {0x670E0AE9u, 1}, /* Chops Colour */
    {0x67C224C3u, 7}, /* Leg Lower Left Front */
    {0x67F648CFu, 9}, /* Category 67F648CF */
    {0x68A2BD50u, 7}, /* Chest Right */
    {0x69057228u, 7}, /* Arm Lower Left */
    {0x690FFEE0u, 3}, /* Sweatshirts */
    {0x69DABB8Bu, 7}, /* Chest Full */
    {0x6B3970A2u, 7}, /* Arm Upper Right Left */
    {0x6D3BD689u, 6}, /* Category 6D3BD689 */
    {0x6F3150CEu, 8}, /* Armpit Hair Colour */
    {0x7054A1BBu, 7}, /* Back Upper Right */
    {0x70C99FC5u, 7}, /* Wrist Left Front */
    {0x70D4BE6Au, 3}, /* Hoodies */
    {0x7505EF42u, 2}, /* Masks */
    {0x75682F2Au, 9}, /* Gore Left Forearm */
    {0x75EB5122u, 7}, /* Leg Sleeve Left */
    {0x764D8A26u, 7}, /* Arm Upper Left Back */
    {0x766EF65Au, 7}, /* Body Upper */
    {0x768BC00Au, 4}, /* Underwear */
    {0x76F0E272u, 6}, /* Aprons */
    {0x775184B7u, 8}, /* Chest Hair */
    {0x777EC6EFu, 5}, /* Boots */
    {0x78925E45u, 7}, /* Back Middle Left */
    {0x7939AA29u, 6}, /* Rings */
    {0x7A4CDFC3u, 2}, /* Goggles */
    {0x7B420F92u, 5}, /* Socks */
    {0x7BB43CD5u, 7}, /* Face Temple Right */
    {0x7C50AD43u, 1}, /* Brows */
    {0x7D96F91Au, 9}, /* Gore Leftleg */
    {0x7FE84E9Eu, 6}, /* Watches */
    {0x7FEA21F5u, 7}, /* Arm Lower Right */
    {0x8111ACBDu, 7}, /* Hand Fingers Left */
    {0x822A4D8Cu, 7}, /* Arm Shoulder Left */
    {0x83973CBAu, 1}, /* Makeup Blush */
    {0x83A664E7u, 1}, /* Lashes */
    {0x83BC550Au, 0}, /* Hair Colour */
    {0x85BEA57Au, 9}, /* Gore Right Hand */
    {0x864B03AEu, 0}, /* Hair Styles */
    {0x86CC072Bu, 7}, /* Category 86CC072B */
    {0x877A2CF7u, 6}, /* Suspenders */
    {0x8821AB7Cu, 6}, /* Category 8821AB7C */
    {0x8C8F5410u, 1}, /* Category 8C8F5410 */
    {0x8CBFFD53u, 1}, /* Makeup Eyeshadow */
    {0x8CF610FCu, 7}, /* Face Ear Right Front */
    {0x8E88BCDEu, 4}, /* Armor Leg */
    {0x8EC4F0AAu, 7}, /* Back Left */
    {0x8F0FEB71u, 1}, /* Category 8F0FEB71 */
    {0x9043C230u, 2}, /* Category 9043C230 */
    {0x904BB7CEu, 8}, /* Leg Hair */
    {0x907FEA74u, 6}, /* Category 907FEA74 */
    {0x908852AFu, 3}, /* Bodysuit */
    {0x9162191Cu, 9}, /* Gore Right Arm */
    {0x917311A8u, 4}, /* Shorts */
    {0x926F8865u, 8}, /* Leg Hair Colour */
    {0x93D0787Eu, 6}, /* Category 93D0787E */
    {0x93D8D754u, 3}, /* Towel */
    {0x9410E79Cu, 7}, /* Category 9410E79C */
    {0x96B79275u, 3}, /* Bodices */
    {0x97C8F4C1u, 6}, /* Category 97C8F4C1 */
    {0x97D58B97u, 7}, /* Wrist Left */
    {0x980C20E1u, 7}, /* Back Upper Centre */
    {0x9961882Fu, 9}, /* Gore Left Hand */
    {0x99AD9136u, 7}, /* Category 99AD9136 */
    {0x99D0276Fu, 9}, /* Gore Rightleg */
    {0x9AB1C4DEu, 7}, /* Arm Upper Left */
    {0x9B1A6338u, 1}, /* Mustache Colour */
    {0x9D5A4281u, 9}, /* Category 9D5A4281 */
    {0x9F28E232u, 7}, /* Butt Right */
    {0x9F7CE58Fu, 1}, /* Makeup Lipstick */
    {0xA0D27180u, 6}, /* Back Packs */
    {0xA0E3AB7Fu, 4}, /* Skirts */
    {0xA228CC57u, 8}, /* Body Hair */
    {0xA34E73FAu, 7}, /* Face Brow Right */
    {0xA3F0DB54u, 6}, /* Category A3F0DB54 */
    {0xA44564F4u, 9}, /* Category A44564F4 */
    {0xA4782C36u, 7}, /* Hand Knuckles Right */
    {0xA478703Eu, 6}, /* Lights */
    {0xA618C5C9u, 6}, /* Medical */
    {0xA7557DF9u, 1}, /* Category A7557DF9 */
    {0xA87A2E0Fu, 7}, /* Ribs Left */
    {0xA997270Cu, 3}, /* Bras */
    {0xA9B16C2Eu, 1}, /* Category A9B16C2E */
    {0xAA6996B4u, 7}, /* Leg Upper Right Back */
    {0xAB86A011u, 7}, /* Category AB86A011 */
    {0xABB2213Bu, 7}, /* Arm Elbow Left */
    {0xAC641C9Au, 3}, /* Gilets */
    {0xAC82AD6Bu, 3}, /* Full Body */
    {0xAD666F11u, 7}, /* Arm Upper Left Front */
    {0xAEF4908Bu, 7}, /* Category AEF4908B */
    {0xB0EA2A38u, 7}, /* Leg Upper Right Front */
    {0xB1B19590u, 6}, /* Teeth Accessories */
    {0xB249C93Bu, 7}, /* Arm Shoulder Right */
    {0xB26C3DA4u, 9}, /* Category B26C3DA4 */
    {0xB26E035Du, 3}, /* Lingerie */
    {0xB28D1F1Au, 7}, /* Hand Right */
    {0xB3024C9Fu, 7}, /* Wrist Right */
    {0xB3A919F8u, 7}, /* Category B3A919F8 */
    {0xB4489362u, 6}, /* Tapes */
    {0xB451C220u, 1}, /* Category B451C220 */
    {0xB7174333u, 3}, /* T-Shirts */
    {0xB7E33546u, 7}, /* Body Full */
    {0xB7F3ECA1u, 6}, /* Fingernails */
    {0xB82D0DBAu, 3}, /* Jackets */
    {0xB9339A05u, 7}, /* Category B9339A05 */
    {0xB9AA0034u, 7}, /* Feet Right */
    {0xBA509595u, 7}, /* Category BA509595 */
    {0xBB5A1E47u, 1}, /* Lashes Colour */
    {0xBBA335B4u, 7}, /* Category BBA335B4 */
    {0xBC5D1108u, 1}, /* Brows Colour */
    {0xBC87A0F7u, 6}, /* Slings */
    {0xBD42380Eu, 1}, /* Chin Colour */
    {0xBEF4A1E0u, 7}, /* Leg Lower Right Back */
    {0xBF5ADFAFu, 6}, /* Category BF5ADFAF */
    {0xBF71443Eu, 9}, /* Category BF71443E */
    {0xBF718B3Au, 2}, /* Wraps */
    {0xC003799Bu, 1}, /* Piercing Brow Left */
    {0xC14BD9A6u, 7}, /* Arm Sleeve Right Left */
    {0xC551E613u, 8}, /* Chest Hair Colour */
    {0xC612EE21u, 6}, /* Anklets */
    {0xC671ACAFu, 7}, /* Category C671ACAF */
    {0xC7950F0Fu, 7}, /* Torso Left */
    {0xC9469A2Bu, 6}, /* Toenails */
    {0xCB9390D3u, 6}, /* Category CB9390D3 */
    {0xCC2298F7u, 1}, /* Piercing Earlobes */
    {0xCC22B759u, 9}, /* Gore Right Foot */
    {0xCDD20C03u, 7}, /* Torso Front */
    {0xCEAA17C8u, 1}, /* Category CEAA17C8 */
    {0xD069DA5Au, 9}, /* Category D069DA5A */
    {0xD24982FDu, 7}, /* Neck Back */
    {0xD26C92CCu, 6}, /* Cape */
    {0xD37F7931u, 7}, /* Torso Centre */
    {0xD45CC3CEu, 1}, /* Makeup Face Full */
    {0xD471D47Du, 9}, /* Gore Right Calf */
    {0xD53ACC89u, 7}, /* Leg Upper Right Left */
    {0xD5B7625Fu, 7}, /* Leg Knee Left */
    {0xD5CF893Bu, 7}, /* Torso Right */
    {0xD611EBF9u, 9}, /* Category D611EBF9 */
    {0xD62A11F3u, 6}, /* Category D62A11F3 */
    {0xD75A045Fu, 7}, /* Hand Fingers Right */
    {0xD775ABE6u, 7}, /* Arm Elbow Left Back */
    {0xD7C6BADDu, 5}, /* Shoes */
    {0xD8A1F180u, 9}, /* Category D8A1F180 */
    {0xD92E8039u, 9}, /* Category D92E8039 */
    {0xD9548C42u, 6}, /* Category D9548C42 */
    {0xDB2820CBu, 7}, /* Back Middle Right */
    {0xDBB8D59Au, 6}, /* Category DBB8D59A */
    {0xDBD8D6C2u, 7}, /* Ankle Left Back */
    {0xDF1E409Bu, 1}, /* Piercing Nose */
    {0xDF36F560u, 9}, /* Gore Left Calf */
    {0xDFB2BD42u, 1}, /* Makeup Brows Colour */
    {0xE067789Fu, 3}, /* Dresses */
    {0xE06D30CEu, 3}, /* Coats */
    {0xE0BB7418u, 7}, /* Category E0BB7418 */
    {0xE1251173u, 7}, /* Arm Lower Left Back */
    {0xE193801Eu, 6}, /* Holsters Leg */
    {0xE232C2D2u, 7}, /* Face Cheekbone Left */
    {0xE3A17FE7u, 7}, /* Category E3A17FE7 */
    {0xE534FD0Fu, 7}, /* Category E534FD0F */
    {0xE5F78EECu, 9}, /* Category E5F78EEC */
    {0xE6D5B700u, 6}, /* Gun Straps */
    {0xE841A2E9u, 9}, /* Gore Left Arm */
    {0xE85F0996u, 7}, /* Back Right */
    {0xE8E4417Bu, 7}, /* Category E8E4417B */
    {0xE9E4A2EBu, 7}, /* Torso Full */
    {0xEABE0032u, 6}, /* Gloves */
    {0xEB4099EEu, 7}, /* Head Full */
    {0xEB636BB7u, 7}, /* Leg Upper Left Back */
    {0xEBD570E3u, 7}, /* Category EBD570E3 */
    {0xEC45046Eu, 7}, /* Face Brow Left */
    {0xEC4B0EE5u, 9}, /* Category EC4B0EE5 */
    {0xED13B364u, 7}, /* Leg Upper Right */
    {0xEE2DEA2Bu, 9}, /* Category EE2DEA2B */
    {0xF13CC158u, 7}, /* Feet Left */
    {0xF1BA7686u, 7}, /* Neck Full */
    {0xF3A56B84u, 7}, /* Arm Upper Right */
    {0xF4A6ACA1u, 7}, /* Leg Knee Right */
    {0xF693CF81u, 1}, /* Chops */
    {0xF8BB65BEu, 3}, /* Armor Torso */
    {0xF964BFB7u, 6}, /* Dog Tags */
    {0xF969C61Bu, 7}, /* Face Forehead Right */
    {0xFA521FA8u, 6}, /* Category FA521FA8 */
    {0xFC7D53D9u, 7}, /* Category FC7D53D9 */
    {0xFCC0C531u, 7}, /* Face Ear Left Back */
    {0xFD51EE81u, 7}, /* Arm Elbow Right */
    {0xFD866D63u, 7}, /* Category FD866D63 */
    {0xFDE1C3B3u, 7}, /* Stomach Right */
};
#define NCATS ((int)(sizeof CATS / sizeof CATS[0]))
