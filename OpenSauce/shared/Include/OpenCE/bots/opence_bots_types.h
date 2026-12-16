/*
 * OpenCE bots -> OpenSauce: boundary types.
 *
 * The OpenSauce side never includes OpenCE's engine headers. Those describe
 * OpenCE's own re-implementation of the engine, whose runtime datum layout is
 * NOT Halo CE 1.10's (the one OpenSauce targets): OpenCE's object datum is
 * 0x1A4 bytes, CE 1.10's is 0x1F4. The structures below mirror, field by
 * field, only what crosses the boundary between the OpenSauce code and the
 * vendored OpenCE bot sources, so that the bridge never has to guess an
 * offset and so that the translation stays in one auditable place.
 *
 * opence_bots_layout_audit.c proves, at compile time, that every mirror here
 * matches the definition in OpenCE's headers exactly (offsets and sizes).
 *
 * The mirrors are compiled in two translation units with two different
 * packings: the OpenCE sources are compiled with /Zp8 (the alignment their
 * headers were written for) and the OpenSauce ones with /Zp1. The packing is
 * therefore pinned here, so that a mirror is always laid out the way OpenCE
 * lays its own structures out, whatever the compiler's default is.
 */
#ifndef OPENCE_BOTS_TYPES_H
#define OPENCE_BOTS_TYPES_H

#pragma pack(push, 8)

/* the assertion has to work in C (the audit) and in C++ (the module) */
#if defined(__cplusplus)
#	define OPENCE_BOTS_STATIC_ASSERT(name, condition) static_assert(condition, #name)
#else
#	define OPENCE_BOTS_STATIC_ASSERT(name, condition) typedef char name[(condition) ? 1 : -1]
#endif

/* ------------------------------------------------------------------ */
/* physics/collisions.h: struct collision_result (0x50)                 */
/* ------------------------------------------------------------------ */
struct opence_collision_result
{
	short type;								/* 0x00 */
	short pad_02;							/* 0x02 */
	long start_leaf_index;					/* 0x04 */
	short start_cluster_index;				/* 0x08 */
	unsigned short start_bonus;				/* 0x0A */
	long leaf_index;						/* 0x0C */
	short cluster_index;					/* 0x10 */
	unsigned short bonus;					/* 0x12 */
	float t;								/* 0x14 */
	float point[3];							/* 0x18 */
	float plane[4];							/* 0x24 */
	short material_type;					/* 0x34 */
	unsigned short material_type_pad;		/* 0x36 */
	long object_index;						/* 0x38 */
	short region_index;						/* 0x3C */
	short node_index;						/* 0x3E */
	short bsp_index;						/* 0x40 */
	short pad_42;							/* 0x42 */
	long surface_index;						/* 0x44 */
	long plane_designator;					/* 0x48 */
	unsigned char flags;					/* 0x4C */
	unsigned char breakable_surface_index;	/* 0x4D */
	short material_index;					/* 0x4E */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_collision_result_size, sizeof(struct opence_collision_result) == 0x50);

/* physics/collisions.h: enum collision_result */
enum opence_collision_result_type
{
	_opence_collision_result_media = 0,
	_opence_collision_result_mesh,
	_opence_collision_result_structure,
	_opence_collision_result_object,
};

/* ------------------------------------------------------------------ */
/* game/players.h: struct player_action (0x20)                          */
/* ------------------------------------------------------------------ */
struct opence_player_action
{
	unsigned long control_flags;			/* 0x00 */
	float desired_facing_yaw;				/* 0x04 */
	float desired_facing_pitch;				/* 0x08 */
	float throttle_i;						/* 0x0C */
	float throttle_j;						/* 0x10 */
	float primary_trigger;					/* 0x14 */
	short desired_weapon_index;				/* 0x18 */
	short desired_grenade_index;			/* 0x1A */
	short desired_zoom_level;				/* 0x1C */
	short pad;								/* 0x1E */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_player_action_size, sizeof(struct opence_player_action) == 0x20);

/* ------------------------------------------------------------------ */
/* game/players.h: struct network_player (0x20)                         */
/* ------------------------------------------------------------------ */
struct opence_network_player
{
	wchar_t name[12];						/* 0x00 */
	short primary_color_index;				/* 0x18 */
	short icon_index;						/* 0x1A */
	char machine_index;						/* 0x1C */
	char controller_index;					/* 0x1D */
	char team_index;						/* 0x1E */
	char player_list_index;					/* 0x1F */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_network_player_size, sizeof(struct opence_network_player) == 0x20);

/* ------------------------------------------------------------------ */
/* objects/objects.h: struct object_iterator (0x10)                     */
/* ------------------------------------------------------------------ */
struct opence_object_iterator
{
	unsigned long type_flags;				/* 0x00 */
	unsigned char flags;					/* 0x04 */
	short absolute_index;					/* 0x06 */
	long index;								/* 0x08 */
	unsigned long signature;				/* 0x0C */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_object_iterator_size, sizeof(struct opence_object_iterator) == 0x10);

/* ------------------------------------------------------------------ */
/* memory/data.h: struct data_iterator (0x10)                            */
/* ------------------------------------------------------------------ */
struct opence_data_iterator
{
	void* data;								/* 0x00 */
	short absolute_index;					/* 0x04 */
	short pad;								/* 0x06 */
	long datum_index;						/* 0x08 */
	unsigned long signature;				/* 0x0C */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_data_iterator_size, sizeof(struct opence_data_iterator) == 0x10);

/* ------------------------------------------------------------------ */
/* OpenCE's runtime datums, mirrored at OpenCE's own layout              */
/*                                                                      */
/* These are the buffers the bridge hands to the vendored bots: the     */
/* live CE 1.10 datums are translated field by field into them, so no    */
/* OpenCE header has to be ported and no CE pointer is ever cast to an  */
/* OpenCE type. opence_bots_layout_audit.c proves every mirrored field  */
/* sits at the offset the bots' headers give it.                        */
/* ------------------------------------------------------------------ */

/* physics/objects/objects.h: struct object_datum (0x1A4) */
struct opence_object_datum
{
	long definition_index;				/* 0x000 */
	unsigned long flags;				/* 0x004 */
	long magic_number;					/* 0x008 */
	float position[3];					/* 0x00C */
	float translational_velocity[3];	/* 0x018 */
	float forward[3];					/* 0x024 */
	float up[3];						/* 0x030 */
	float angular_velocity[3];			/* 0x03C */
	unsigned char pad_048[8];			/* 0x048 location */
	float bounding_sphere_center[3];	/* 0x050 */
	float bounding_sphere_radius;		/* 0x05C */
	float scale;						/* 0x060 */
	short type;							/* 0x064 */
	unsigned short render_flags;		/* 0x066 */
	short owner_team_index;				/* 0x068 */
	short name_index;					/* 0x06A */
	short idle_ticks;					/* 0x06C */
	short variant_number;				/* 0x06E */
	long owner_player_index;			/* 0x070 */
	long owner_object_index;			/* 0x074 */
	unsigned char pad_078[0x10];		/* 0x078 definition index, animation */
	float maximum_body_vitality;		/* 0x088 */
	float maximum_shield_vitality;		/* 0x08C */
	float body_vitality;				/* 0x090 */
	float shield_vitality;				/* 0x094 */
	unsigned char pad_098[0x1E];		/* 0x098 */
	unsigned short damage_flags;		/* 0x0B6 */
	unsigned char pad_0B8[0x14];		/* 0x0B8 */
	long parent_object_index;			/* 0x0CC */
	unsigned char pad_0D0[0xD4];		/* 0x0D0 */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_object_datum_size, sizeof(struct opence_object_datum) == 0x1A4);

/* units/units.h: struct unit_datum (0x424) */
struct opence_unit_datum
{
	struct opence_object_datum object;	/* 0x000 */
	unsigned char pad_1A4[0x10];		/* 0x1A4 */
	unsigned long flags;				/* 0x1B4 */
	unsigned char pad_1B8[0x10];		/* 0x1B8 */
	long player_index;					/* 0x1C8 */
	unsigned char pad_1CC[0xD6];		/* 0x1CC */
	short current_weapon_index;			/* 0x2A2 */
	unsigned char pad_2A4[4];			/* 0x2A4 */
	long weapon_object_indices[4];		/* 0x2A8 */
	unsigned char pad_2B8[0x14];		/* 0x2B8 */
	char current_grenade_index;			/* 0x2CC */
	char desired_grenade_index;			/* 0x2CD */
	char grenade_counts[2];				/* 0x2CE */
	char current_zoom_level;			/* 0x2D0 */
	char desired_zoom_level;			/* 0x2D1 */
	unsigned char pad_2D2[0x5A];		/* 0x2D2 */
	float active_camouflage;			/* 0x32C */
	unsigned char pad_330[0xF4];		/* 0x330 */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_unit_datum_size, sizeof(struct opence_unit_datum) == 0x424);

/* units/bipeds.h: struct biped_datum (0x4EC) */
struct opence_biped_datum
{
	struct opence_unit_datum unit;		/* 0x000 */
	unsigned char pad_424[0xC];			/* 0x424 */
	long support_surface_index;			/* 0x430 */
	unsigned char pad_434[0xB8];		/* 0x434 */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_biped_datum_size, sizeof(struct opence_biped_datum) == 0x4EC);

/* items/items.h: struct item_datum (0x1DC) */
struct opence_item_datum
{
	struct opence_object_datum object;	/* 0x000 */
	unsigned long flags;				/* 0x1A4 */
	unsigned char pad_1A8[8];			/* 0x1A8 */
	long ignore_object_index;			/* 0x1B0 */
	unsigned char pad_1B4[4];			/* 0x1B4 */
	long item_on_rest_object_index;		/* 0x1B8 */
	unsigned char pad_1BC[0x20];		/* 0x1BC */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_item_datum_size, sizeof(struct opence_item_datum) == 0x1DC);

/* items/weapons.h: struct weapon_datum (0x27C) */
struct opence_weapon_datum
{
	struct opence_item_datum item;		/* 0x000 */
	unsigned long flags;				/* 0x1DC */
	unsigned char pad_1E0[0x4C];		/* 0x1E0..0x22B */
	float trigger0_error;				/* 0x22C weapon.triggers[0].error */
	unsigned char pad_230[0x28];		/* 0x230..0x257 */
	unsigned char pad_258[6];			/* 0x258..0x25D */
	short magazine0_rounds_total;		/* 0x25E */
	short magazine0_rounds_loaded;		/* 0x260 */
	unsigned char pad_262[0x1A];		/* 0x262 */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_weapon_datum_size, sizeof(struct opence_weapon_datum) == 0x27C);

/* game/game.h: struct game_statistics (0x3C) */
struct opence_game_statistics
{
	unsigned char pad_000[0xC];			/* 0x000 */
	short kills[4];						/* 0x00C */
	unsigned char pad_014[0xA];			/* 0x014 */
	short deaths;						/* 0x01E */
	unsigned char pad_020[0x1C];		/* 0x020 */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_game_statistics_size, sizeof(struct opence_game_statistics) == 0x3C);

/* game/players.h: struct player_datum (0xD4) */
struct opence_player_datum
{
	short identifier;					/* 0x000 */
	short local_player_index;			/* 0x002 */
	wchar_t name[12];					/* 0x004 */
	long squad_index;					/* 0x01C */
	long team_index;					/* 0x020 */
	long action_object_index;			/* 0x024 */
	short action_result;				/* 0x028 */
	short action_seat_index;			/* 0x02A */
	long respawn_timer;					/* 0x02C */
	long respawn_penalty;				/* 0x030 */
	long unit_index;					/* 0x034 */
	long dead_unit_index;				/* 0x038 */
	short cluster_index;				/* 0x03C */
	unsigned char swapped_weapons;		/* 0x03E */
	unsigned char pad_03F;				/* 0x03F */
	long aim_assist_unit_index;			/* 0x040 */
	long aim_assist_timestamp;			/* 0x044 */
	wchar_t network_player_name[12];	/* 0x048 */
	short network_player_primary_color;	/* 0x060 */
	short network_player_icon;			/* 0x062 */
	char network_player_machine_index;	/* 0x064 */
	char network_player_controller_index;/*0x065 */
	char network_player_team_index;		/* 0x066 */
	char network_player_list_index;		/* 0x067 */
	short powerup_durations[2];			/* 0x068 */
	float speed_multiplier;				/* 0x06C */
	long teleporter_index;				/* 0x070 */
	long state_message;					/* 0x074 */
	long state_message_player_index;	/* 0x078 */
	long player_display_index;			/* 0x07C */
	unsigned char pad_080[4];			/* 0x080 */
	long death_time;					/* 0x084 */
	long multiplayer_special;			/* 0x088 */
	struct opence_game_statistics statistics; /* 0x08C */
	long telefrag_timeout;				/* 0x0C8 */
	long quit_out_of_game_time;			/* 0x0CC */
	unsigned char is_blocking_teleporter;/* 0x0D0 */
	unsigned char quit_out_of_game;		/* 0x0D1 */
	unsigned char pad_0D2[2];			/* 0x0D2 */
};
OPENCE_BOTS_STATIC_ASSERT(opence_bots_player_datum_size, sizeof(struct opence_player_datum) == 0xD4);

#pragma pack(pop)

#endif /* OPENCE_BOTS_TYPES_H */
