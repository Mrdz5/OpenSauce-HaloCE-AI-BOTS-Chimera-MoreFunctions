/*
 * OpenCE bots -> OpenSauce: the pathfinding boundary.
 *
 * Halo CE 1.10's maps carry no pathfinding data: the 'sbsp' tag's
 * pathfinding_surfaces and pathfinding_edges blocks are empty, and the
 * stock AI navigates over the collision BSP instead. OpenCE's path
 * subsystem, on the other hand, is a graph over the pathfinding surfaces
 * of a map, with its own path_state (82KB), its own heap and its own
 * smoothing, and it reads the walkability of a surface out of the
 * pathfinding_surfaces bytes.
 *
 * The bots cannot use that subsystem as it is: there are no pathfinding
 * surfaces to read. What is done here instead:
 *
 *  - The OpenSauce side (opence_bots_pathfinder.cpp) builds a graph over
 *    the live map's collision BSP and searches it: the surfaces that a
 *    biped can stand on (the ones whose plane is level enough) are the
 *    nodes, the edges they share are the links.
 *
 *  - The OpenCE side (opence_bots_path_api.c) answers the path API that
 *    the vendored bots expect (path_state_find, path_state_build_path,
 *    path_smooth, path_node_from_hash_table), fills OpenCE's own
 *    path_state with the search's answer, and hands the bots the map's
 *    structure in OpenCE's own structures, with the walkability of every
 *    collision surface in the pathfinding_surfaces bytes that OpenCE's
 *    code reads.
 *
 * The two sides talk through the neutral structures below: they are
 * filled field by field on one side and copied field by field on the
 * other, never cast onto each other. opence_bots_layout_audit.c proves
 * that they are laid out exactly as OpenCE's own structures are.
 */
#ifndef OPENCE_BOTS_PATH_H
#define OPENCE_BOTS_PATH_H

#pragma pack(push, 8)

/* ------------------------------------------------------------------ */
/* physics/collision_bsp_definitions.h: the collision BSP's elements   */
/*                                                                     */
/* The names are the neutral ones; the fields are the ones of Halo CE  */
/* 1.10's collision BSP (the same order and the same widths as the    */
/* game's), so that the translation is a copy of fields and not of     */
/* bytes.                                                             */
/* ------------------------------------------------------------------ */
struct opence_bots_bsp_surface
{
	long plane_designator;				/* 0x00 */
	long first_edge_index;				/* 0x04 */
	unsigned char flags;				/* 0x08 */
	unsigned char breakable_surface_index;	/* 0x09 */
	short material_index;				/* 0x0A */
};

struct opence_bots_bsp_edge
{
	long vertex_indices[2];				/* 0x00 */
	long edge_indices[2];				/* 0x08 */
	long surface_indices[2];			/* 0x10 */
};

struct opence_bots_bsp_vertex
{
	float point[3];					/* 0x00 */
	long first_edge_index;			/* 0x0C */
};

/* ------------------------------------------------------------------ */
/* ai/path.h: struct path_step                                          */
/*                                                                     */
/* A step of a path: the surface the step is on, and the point to      */
/* reach. It is the same structure as the one OpenCE's path code uses,  */
/* under a neutral name (the audit proves it).                         */
/* ------------------------------------------------------------------ */
struct opence_bots_path_step
{
	long surface_index;				/* 0x00 */
	float point[3];					/* 0x04 */
};

/* the pathfinding surface flags CE 1.10's maps do not carry: the bits
   OpenCE's path code reads out of the pathfinding_surfaces bytes */
enum
{
	opence_bots_pathfinding_surface_walkable_bit = 6,
	opence_bots_pathfinding_surface_breakable_bit = 7,
};

/* the most surfaces a search holds: the bots' paths are at most 64
   steps long (OpenCE's path code's own limit) */
#define OPENCE_BOTS_PATH_MAXIMUM_NODES 64

#pragma pack(pop)

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The OpenSauce side: the map's collision BSP and the pathfinder over
 * it. The calling convention is spelled out (in C, it goes after the
 * return type): the OpenCE sources are compiled with the project's
 * stdcall default, these are not.
 */
long __cdecl opence_bots_bsp_surface_count(void);
long __cdecl opence_bots_bsp_edge_count(void);
long __cdecl opence_bots_bsp_vertex_count(void);
int __cdecl opence_bots_bsp_get_surface(long index, struct opence_bots_bsp_surface* surface);
int __cdecl opence_bots_bsp_get_edge(long index, struct opence_bots_bsp_edge* edge);
int __cdecl opence_bots_bsp_get_vertex(long index, struct opence_bots_bsp_vertex* vertex);
unsigned char __cdecl opence_bots_bsp_get_pathfinding_flags(long index);

/* the map's BSP, as a token: it changes whenever the map's BSP does, so
   that the OpenCE side knows to make its copy again */
unsigned long __cdecl opence_bots_bsp_token(void);

/* forgets the map's BSP (the bots' map lifecycle) */
void __cdecl opence_bots_path_reset(void);

/*
 * Searches the collision BSP from a surface to another one.
 *
 * The nodes written are the path's surfaces, from the start to the
 * surface the search reached, each with the point the path enters it
 * by. The walkability of a surface is read out of the walkable_surfaces
 * bytes (the bots' own copy of them, with the surfaces they closed
 * cleared), so the search walks where the bots may walk.
 *
 * Returns the number of nodes written, 0 when there is no way.
 */
long __cdecl opence_bots_path_search(
	long start_surface_index,
	long destination_surface_index,
	float const* start_point,
	float const* destination_point,
	float pathfinding_radius,
	unsigned char const* walkable_surfaces,
	long walkable_surface_count,
	struct opence_bots_path_step* nodes,
	long maximum_nodes,
	float* closest_point);

/*
 * Smooths a path: the raw steps (the points where the path crosses
 * between surfaces) become the few points the bot walks to, each pulled
 * inside the surface it is in and with the corners the path does not
 * need taken off.
 *
 * Returns the number of steps written. The path finishes (it ends at the
 * goal) when *path_finishes is set.
 */
long __cdecl opence_bots_path_smooth(
	float const* start_point,
	long start_surface_index,
	struct opence_bots_path_step const* raw_steps,
	long raw_step_count,
	float pathfinding_radius,
	struct opence_bots_path_step* smoothed_steps,
	long maximum_smoothed_steps,
	int* path_finishes);

#ifdef __cplusplus
};
#endif

#endif /* OPENCE_BOTS_PATH_H */
