/*
 * OpenCE bots -> OpenSauce: the pathfinding (the OpenCE side).
 *
 * This is the side of the pathfinding that the vendored bots talk to: it
 * answers the path API OpenCE's path code answers (path_input_new,
 * path_state_new, path_state_destination, path_state_find,
 * path_state_build_path, path_smooth, path_node_from_hash_table) and it
 * hands the bots the map's structure in OpenCE's own structures.
 *
 * Halo CE 1.10's maps carry no pathfinding surfaces, and OpenCE's path
 * code reads the walkability of a surface out of them. The walkability
 * is therefore worked out here from the map's collision BSP (the
 * OpenSauce side's pathfinder does it, over the live map) and kept in
 * the pathfinding_surfaces bytes of the structure handed to the bots:
 * the bots' own copy of them (with the surfaces they closed cleared) is
 * what the searches then walk over.
 *
 * The searches themselves are the OpenSauce side's: the native
 * pathfinder over the collision BSP. What is done here is the
 * translation of its answer into OpenCE's own path_state: the nodes of
 * the path, the hash table they are found by, and the path's steps.
 */
#include "cseries.h"
#include "math/real_math.h"

#include "ai/path.h"
#include "physics/collision_bsp_definitions.h"
#include "scenario/scenario.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"

#include "opence_bots_path.h"

#include <stdlib.h>

/* ------------------------------------------------------------------ */
/* the map's structure, in OpenCE's own structures                      */
/* ------------------------------------------------------------------ */
static struct
{
	boolean built;
	unsigned long token;
	struct structure_bsp structure;
	struct collision_bsp collision_bsp;
	struct collision_surface* surfaces;
	struct collision_edge* edges;
	struct collision_vertex* vertices;
	byte* walkable;
} g_path;

static void opence_bots_path_release(void)
{
	free(g_path.surfaces);
	free(g_path.edges);
	free(g_path.vertices);
	free(g_path.walkable);
	csmemset(&g_path, 0, sizeof(g_path));
}

/* the map's collision BSP, copied into OpenCE's own structures, with the
   walkability of every collision surface in the pathfinding surfaces the
   bots' code reads */
static boolean opence_bots_path_build(void)
{
	struct opence_bots_bsp_surface surface;
	struct opence_bots_bsp_edge edge;
	struct opence_bots_bsp_vertex vertex;
	long surface_count, edge_count, vertex_count, index;

	surface_count = opence_bots_bsp_surface_count();
	edge_count = opence_bots_bsp_edge_count();
	vertex_count = opence_bots_bsp_vertex_count();
	if(surface_count <= 0 || edge_count <= 0 || vertex_count <= 0)
		return FALSE;

	g_path.surfaces = (struct collision_surface*)malloc((size_t)surface_count * sizeof(struct collision_surface));
	g_path.edges = (struct collision_edge*)malloc((size_t)edge_count * sizeof(struct collision_edge));
	g_path.vertices = (struct collision_vertex*)malloc((size_t)vertex_count * sizeof(struct collision_vertex));
	g_path.walkable = (byte*)malloc((size_t)surface_count);
	if(!g_path.surfaces || !g_path.edges || !g_path.vertices || !g_path.walkable)
	{
		opence_bots_path_release();
		return FALSE;
	}

	for(index = 0; index < surface_count; index++)
	{
		if(!opence_bots_bsp_get_surface(index, &surface))
		{
			opence_bots_path_release();
			return FALSE;
		}

		g_path.surfaces[index].plane_designator = surface.plane_designator;
		g_path.surfaces[index].first_edge_index = surface.first_edge_index;
		g_path.surfaces[index].flags = surface.flags;
		g_path.surfaces[index].breakable_surface_index = surface.breakable_surface_index;
		g_path.surfaces[index].material_index = surface.material_index;

		/* the walkability of the surface, in the bytes OpenCE's path code
		   reads it out of */
		g_path.walkable[index] = opence_bots_bsp_get_pathfinding_flags(index);
	}

	for(index = 0; index < edge_count; index++)
	{
		if(!opence_bots_bsp_get_edge(index, &edge))
		{
			opence_bots_path_release();
			return FALSE;
		}

		g_path.edges[index].vertex_indices[0] = edge.vertex_indices[0];
		g_path.edges[index].vertex_indices[1] = edge.vertex_indices[1];
		g_path.edges[index].edge_indices[0] = edge.edge_indices[0];
		g_path.edges[index].edge_indices[1] = edge.edge_indices[1];
		g_path.edges[index].surface_indices[0] = edge.surface_indices[0];
		g_path.edges[index].surface_indices[1] = edge.surface_indices[1];
	}

	for(index = 0; index < vertex_count; index++)
	{
		if(!opence_bots_bsp_get_vertex(index, &vertex))
		{
			opence_bots_path_release();
			return FALSE;
		}

		g_path.vertices[index].point.x = vertex.point[0];
		g_path.vertices[index].point.y = vertex.point[1];
		g_path.vertices[index].point.z = vertex.point[2];
		g_path.vertices[index].first_edge_index = vertex.first_edge_index;
	}

	csmemset(&g_path.collision_bsp, 0, sizeof(g_path.collision_bsp));
	g_path.collision_bsp.surfaces.count = surface_count;
	g_path.collision_bsp.surfaces.address = g_path.surfaces;
	g_path.collision_bsp.edges.count = edge_count;
	g_path.collision_bsp.edges.address = g_path.edges;
	g_path.collision_bsp.vertices.count = vertex_count;
	g_path.collision_bsp.vertices.address = g_path.vertices;

	csmemset(&g_path.structure, 0, sizeof(g_path.structure));
	g_path.structure.collision_bsp.count = 1;
	g_path.structure.collision_bsp.address = &g_path.collision_bsp;
	g_path.structure.pathfinding_surfaces.count = surface_count;
	g_path.structure.pathfinding_surfaces.address = g_path.walkable;

	g_path.built = TRUE;
	g_path.token = opence_bots_bsp_token();
	return TRUE;
}

/* the map's structure: made (again) when the map's is another one */
struct structure_bsp* global_structure_bsp_get(void)
{
	const unsigned long token = opence_bots_bsp_token();

	if(g_path.built && g_path.token == token)
		return &g_path.structure;

	opence_bots_path_release();
	if(!opence_bots_path_build())
		return NULL;

	return &g_path.structure;
}

/* ------------------------------------------------------------------ */
/* the path API                                                        */
/* ------------------------------------------------------------------ */

void path_input_new(
	struct path_input* input,
	real pathfinding_radius,
	boolean ignore_broken_surfaces,
	long ignore_source_object_index)
{
	csmemset(input, 0, sizeof(*input));
	input->pathfinding_radius = pathfinding_radius;
	input->ignore_broken_surfaces = ignore_broken_surfaces;
	input->ignore_source_object_index = ignore_source_object_index;
	input->ignore_target_object_index = NONE;
}

void path_input_set_start(
	struct path_input* input,
	real_point3d const* start_point,
	long start_surface_index)
{
	input->start_valid = TRUE;
	input->start_point = *start_point;
	input->start_surface_index = start_surface_index;
}

void path_input_set_attractor(
	struct path_input* input,
	real_point3d const* attractor_point,
	real attractor_radius,
	long attractor_object_index,
	real attractor_weight)
{
	input->attractor_valid = TRUE;
	input->attractor_point = *attractor_point;
	input->attractor_radius = attractor_radius;
	input->attractor_object_index = attractor_object_index;
	input->attractor_weight = attractor_weight;
}

void path_input_set_search_bounds(
	struct path_input* input,
	real search_maximum_distance)
{
	input->search_bounded = TRUE;
	input->search_maximum_distance = search_maximum_distance;
}

void path_state_new(
	struct path_input const* input,
	struct path_state* state,
	struct path_debug_storage* debug)
{
	csmemset(state, 0, sizeof(*state));
	state->structure = global_structure_bsp_get();
	state->input = *input;
	state->debug = debug;
}

void path_state_destination(
	struct path_state* state,
	real_point3d const* destination_point,
	long destination_surface_index,
	real destination_accept_radius)
{
	state->destination_valid = TRUE;
	state->destination.point = *destination_point;
	state->destination.surface_index = destination_surface_index;
	state->destination.target_radius = destination_accept_radius;
}

/* the node of a surface in the hash table, as OpenCE's path code keeps it:
   the surface's index is the key, the node's index the value */
short path_node_from_hash_table(
	struct path_state* state,
	long surface_index)
{
	short node_index;
	short slot;

	slot = (short)((surface_index & 0x1FF) << 3);
	do
	{
		node_index = state->hash_table[slot];
		slot = (short)((slot + 1) & 0xFFF);
	}
	while(node_index != NONE &&
		state->node_list[node_index].surface_index != surface_index);

	return node_index;
}

boolean path_state_find(
	struct path_state* state)
{
	struct opence_bots_path_step nodes[OPENCE_BOTS_PATH_MAXIMUM_NODES];
	byte const* walkable;
	long walkable_count, node_count, index;

	if(!state || !state->destination_valid || !state->input.start_valid || !state->structure)
		return FALSE;

	/* the walkable surfaces the bots' searches read: their own copy of them,
	   with the surfaces they closed cleared */
	walkable = (byte const*)state->structure->pathfinding_surfaces.address;
	walkable_count = state->structure->pathfinding_surfaces.count;

	node_count = opence_bots_path_search(
		state->input.start_surface_index,
		state->destination.surface_index,
		(float const*)&state->input.start_point.x,
		(float const*)&state->destination.point.x,
		(float)state->input.pathfinding_radius,
		walkable,
		walkable_count,
		nodes,
		OPENCE_BOTS_PATH_MAXIMUM_NODES,
		NULL);

	state->node_count = 0;
	state->heap_count = 1;
	csmemset(state->hash_table, NONE, sizeof(state->hash_table));
	state->closest_node_index = NONE;
	state->closest_distance = REAL_MAX;
	state->closest_cost_estimate = REAL_MAX;

	for(index = 0; index < node_count; index++)
	{
		struct path_node* node = &state->node_list[state->node_count];
		short slot;

		csmemset(node, 0, sizeof(*node));
		node->parent_node_index = (short)(index == 0 ? NONE : index - 1);
		node->parent_node_surface_index = index == 0 ? NONE : nodes[index - 1].surface_index;
		node->surface_index = nodes[index].surface_index;
		node->entry_point.x = nodes[index].point[0];
		node->entry_point.y = nodes[index].point[1];
		node->entry_point.z = nodes[index].point[2];
		node->depth = (short)index;
		node->child_node_index = NONE;
		node->closest_approach_to_attractor = REAL_MAX;

		/* the hash table: the surface's index is the key */
		slot = (short)((node->surface_index & PATH_HASH_KEY_MASK) << 3);
		while(state->hash_table[slot] != NONE)
		{
			slot = (short)((slot + 1) & PATH_HASH_TABLE_MASK);
		}
		state->hash_table[slot] = (short)state->node_count;

		state->node_count++;
	}

	/* the chain's links */
	for(index = 0; index + 1 < state->node_count; index++)
	{
		state->node_list[index].child_node_index = (short)(index + 1);
	}

	/* the node the search came as close as it could */
	if(state->node_count > 0)
	{
		state->closest_node_index = (short)(state->node_count - 1);
		state->closest_point = state->node_list[state->closest_node_index].entry_point;
		state->closest_distance = distance3d(&state->closest_point, &state->destination.point);
		state->closest_cost_estimate = state->closest_distance;
	}

	return state->node_count > 0;
}

void path_smooth(
	struct path_state* state,
	short raw_step_count,
	struct path_step const* raw_steps,
	short* smoothed_step_count,
	struct path_step* smoothed_steps,
	boolean* steps_finish_path)
{
	struct opence_bots_path_step raw[OPENCE_BOTS_PATH_MAXIMUM_NODES];
	struct opence_bots_path_step smoothed[MAXIMUM_SMOOTHED_PATH_STEPS];
	long count, index;
	int finishes = 0;

	*steps_finish_path = TRUE;
	*smoothed_step_count = 0;

	if(!state || !raw_steps || !smoothed_steps || raw_step_count <= 0)
		return;

	if(raw_step_count > OPENCE_BOTS_PATH_MAXIMUM_NODES)
	{
		raw_step_count = OPENCE_BOTS_PATH_MAXIMUM_NODES;
	}

	for(index = 0; index < raw_step_count; index++)
	{
		raw[index].surface_index = raw_steps[index].surface_index;
		raw[index].point[0] = raw_steps[index].point.x;
		raw[index].point[1] = raw_steps[index].point.y;
		raw[index].point[2] = raw_steps[index].point.z;
	}

	count = opence_bots_path_smooth(
		(float const*)&state->input.start_point.x,
		state->input.start_surface_index,
		raw,
		raw_step_count,
		(float)state->input.pathfinding_radius,
		smoothed,
		MAXIMUM_SMOOTHED_PATH_STEPS,
		&finishes);

	if(count <= 0)
	{
		*steps_finish_path = FALSE;
		return;
	}

	for(index = 0; index < count; index++)
	{
		smoothed_steps[index].surface_index = smoothed[index].surface_index;
		smoothed_steps[index].point.x = smoothed[index].point[0];
		smoothed_steps[index].point.y = smoothed[index].point[1];
		smoothed_steps[index].point.z = smoothed[index].point[2];
	}

	*smoothed_step_count = (short)count;
	if(!finishes)
	{
		*steps_finish_path = FALSE;
	}
}

boolean path_state_build_path(
	struct path_state* state,
	struct path_result* path)
{
	struct path_step raw_steps[OPENCE_BOTS_PATH_MAXIMUM_NODES];
	struct path_step smoothed_steps[MAXIMUM_SMOOTHED_PATH_STEPS];
	short raw_step_count, smoothed_step_count;
	boolean steps_finish_path = TRUE;
	short node_index, child_index = NONE;

	if(!state || !path)
		return FALSE;

	path->valid = FALSE;
	if(!state->destination_valid || state->node_count <= 0)
		return FALSE;

	/* the path's steps: the chain of nodes, from the goal back to the start */
	node_index = path_node_from_hash_table(state, state->destination.surface_index);
	path->endpoint = state->destination;
	if(node_index == NONE)
	{
		node_index = state->closest_node_index;
		path->endpoint.point = state->closest_point;
		path->endpoint.surface_index = state->node_list[node_index].surface_index;
	}
	if(node_index < 0 || node_index >= state->node_count)
		return FALSE;

	raw_step_count = (short)MIN(state->node_list[node_index].depth + 1, OPENCE_BOTS_PATH_MAXIMUM_NODES);
	while(node_index != NONE)
	{
		struct path_node* node = &state->node_list[node_index];

		if(node->depth >= OPENCE_BOTS_PATH_MAXIMUM_NODES)
		{
			steps_finish_path = FALSE;
		}
		else if(node->depth >= 0 && node->depth < raw_step_count)
		{
			raw_steps[node->depth].surface_index = node->surface_index;
			raw_steps[node->depth].point = child_index == NONE ?
				path->endpoint.point : state->node_list[child_index].entry_point;
		}
		else
		{
			return FALSE;
		}

		child_index = node_index;
		node_index = node->parent_node_index;
	}

	/* the steps, smoothed */
	path_smooth(state, raw_step_count, raw_steps, &smoothed_step_count, smoothed_steps, &steps_finish_path);
	if(smoothed_step_count <= 0)
		return FALSE;

	path->valid = TRUE;
	path->endpoint.target_radius = 0.0f;
	path->steps_finish_path = steps_finish_path;
	path->step_count = (char)smoothed_step_count;
	path->step_index = 0;
	csmemcpy(path->steps, smoothed_steps, smoothed_step_count * sizeof(struct path_step));

	return TRUE;
}
