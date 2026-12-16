/*
 * OpenCE bots -> OpenSauce: the pathfinder's test.
 *
 * A test program for the pathfinder's core (opence_bots_pathfinder_core.hpp):
 * it builds a map of its own (a corridor of floors with walls about it, the
 * way Halo CE 1.10's collision BSP is laid out: the surfaces, the edges
 * with their two sides and their two ways on, the vertices) and checks that
 * the pathfinder finds its way through it.
 *
 * It is NOT part of the build (the module's props list it as a header, not
 * as a source to compile): it is a program of its own, run by hand:
 *
 *   cl /nologo /EHsc /I"<repo>\OpenSauce\shared\Include\OpenCE\bots" ^
 *      opence_bots_pathfinder_test.cpp /Fe:pathfinder_test.exe
 *   pathfinder_test.exe
 *
 * The core is a header on purpose, so that this program and the
 * pathfinder that talks to the engine are the same code.
 */
#include "opence_bots_pathfinder_core.hpp"

#include <stdio.h>
#include <vector>

using Yelo::OpenCE::Bots::Path::BuildInput;
using Yelo::OpenCE::Bots::Path::Graph;
using Yelo::OpenCE::Bots::Path::Plane;

static int g_failures = 0;

static void Check(bool condition, const char* what)
{
	if(condition)
	{
		printf("  ok   : %s\n", what);
	}
	else
	{
		printf("  FAIL : %s\n", what);
		g_failures++;
	}
}

/* ------------------------------------------------------------------ */
/* a map of the test's own                                             */
/*                                                                     */
/* A corridor of floor surfaces (10 by 10 units each) with walls about */
/* it. The surfaces, edges and vertices are laid out the way Halo CE    */
/* 1.10's collision BSP is, and the way the game's own collision code  */
/* walks it:                                                         */
/*                                                                     */
/*  - an edge has its two vertices, the two ways on from them (one for */
/*    each of its sides) and the two surfaces on its sides;            */
/*                                                                     */
/*  - a surface's ring of edges is walked by the edge of the side the   */
/*    surface is on: the side is the one the surface is the second of  */
/*    (the right surface), the vertex and the next edge are that side's.*/
/* ------------------------------------------------------------------ */
struct TestMap
{
	std::vector<struct opence_bots_bsp_surface> surfaces;
	std::vector<struct opence_bots_bsp_edge> edges;
	std::vector<struct opence_bots_bsp_vertex> vertices;
	std::vector<Plane> planes;

	/* the floors are the first surfaces, the walls the ones after them */
	int floor_count;
};

static int AddVertex(TestMap& map, float x, float y, float z)
{
	struct opence_bots_bsp_vertex vertex;
	vertex.point[0] = x;
	vertex.point[1] = y;
	vertex.point[2] = z;
	vertex.first_edge_index = 0;
	map.vertices.push_back(vertex);

	return static_cast<int>(map.vertices.size()) - 1;
}

static int AddSurface(TestMap& map, int plane_designator)
{
	struct opence_bots_bsp_surface surface;
	surface.plane_designator = plane_designator;
	surface.first_edge_index = 0;
	surface.flags = 0;
	surface.breakable_surface_index = 0;
	surface.material_index = 0;
	map.surfaces.push_back(surface);

	return static_cast<int>(map.surfaces.size()) - 1;
}

static int AddEdge(TestMap& map, int vertex0, int vertex1, int surface0, int surface1)
{
	struct opence_bots_bsp_edge edge;
	edge.vertex_indices[0] = vertex0;
	edge.vertex_indices[1] = vertex1;
	edge.edge_indices[0] = vertex0;	/* the ring of the first side (fixed below) */
	edge.edge_indices[1] = vertex0;	/* the ring of the second side (fixed below) */
	edge.surface_indices[0] = surface0;
	edge.surface_indices[1] = surface1;
	map.edges.push_back(edge);

	return static_cast<int>(map.edges.size()) - 1;
}

/* the corridor:
 *
 *   the floors, from the left to the right, each 10 by 10 units, and the
 *   walls about them (below, above, at the left, at the right)
 *
 *   the corners of floor i:  A (left, below)  B (right, below)
 *                            C (right, above)  D (left, above)
 *
 *   the floors' rings: the bottom edge, the edge to the right, the top
 *   edge and the edge to the left
 */
static void BuildCorridor(TestMap& map, int floor_count)
{
	map.floor_count = floor_count;

	/* the planes: the floors' (the normal up) and the walls' (the normal
	   sideways, so the walls are not walked on) */
	Plane floor_plane;
	floor_plane.i = 0.0f; floor_plane.j = 0.0f; floor_plane.k = 1.0f; floor_plane.d = 0.0f;
	map.planes.push_back(floor_plane);

	Plane wall_plane;
	wall_plane.i = 0.0f; wall_plane.j = 1.0f; wall_plane.k = 0.0f; wall_plane.d = 0.0f;
	map.planes.push_back(wall_plane);

	/* the vertices: the two ends of every floor's left and right edges */
	std::vector<int> below(floor_count + 1), above(floor_count + 1);
	for(int index = 0; index <= floor_count; index++)
	{
		const float x = static_cast<float>(index) * 10.0f;
		below[index] = AddVertex(map, x, 0.0f, 0.0f);
		above[index] = AddVertex(map, x, 10.0f, 0.0f);
	}

	/* the floors (the first surfaces) and the walls (the ones after them) */
	std::vector<int> floors(floor_count);
	for(int index = 0; index < floor_count; index++)
	{
		floors[index] = AddSurface(map, 0);
	}

	std::vector<int> wall_below(floor_count), wall_above(floor_count);
	for(int index = 0; index < floor_count; index++)
	{
		wall_below[index] = AddSurface(map, 1);
		wall_above[index] = AddSurface(map, 1);
	}
	const int wall_left = AddSurface(map, 1);
	const int wall_right = AddSurface(map, 1);

	/* the floors' bottom and top edges: the floor is on their first side,
	   the wall on their second */
	std::vector<int> bottom(floor_count), top(floor_count);
	for(int index = 0; index < floor_count; index++)
	{
		bottom[index] = AddEdge(map, below[index], below[index + 1], floors[index], wall_below[index]);
		top[index] = AddEdge(map, above[index + 1], above[index], floors[index], wall_above[index]);
	}

	/* the edges to the right of the floors: the floor to the left of one
	   is on their first side, the floor to the right on their second */
	std::vector<int> vertical(floor_count + 1);
	for(int index = 0; index <= floor_count; index++)
	{
		const int left = index - 1;
		const int right = index < floor_count ? index : -1;

		const int surface0 = left >= 0 ? floors[left] : wall_left;
		const int surface1 = right >= 0 ? floors[right] : wall_right;

		vertical[index] = AddEdge(map, below[index], above[index], surface0, surface1);
	}

	/* the rings:
	 *
	 *   a floor's ring: the bottom edge, the edge to the right, the top
	 *   edge and the edge to the left
	 *
	 *   a wall's ring: the edge it is on
	 */
	for(int index = 0; index < floor_count; index++)
	{
		/* the floor's side of the bottom edge (the first) */
		map.edges[bottom[index]].edge_indices[0] = vertical[index + 1];
		map.edges[vertical[index + 1]].edge_indices[0] = top[index];
		map.edges[top[index]].edge_indices[0] = vertical[index];
		map.edges[vertical[index]].edge_indices[1] = bottom[index];

		/* the wall's side of the bottom and top edges (the second) */
		map.edges[bottom[index]].edge_indices[1] = bottom[index];
		map.edges[top[index]].edge_indices[1] = top[index];
	}

	/* the walls at the ends of the corridor */
	map.edges[vertical[0]].edge_indices[0] = vertical[0];
	map.edges[vertical[floor_count]].edge_indices[1] = vertical[floor_count];

	/* the surfaces' first edges */
	for(int index = 0; index < floor_count; index++)
	{
		map.surfaces[floors[index]].first_edge_index = bottom[index];
		map.surfaces[wall_below[index]].first_edge_index = bottom[index];
		map.surfaces[wall_above[index]].first_edge_index = top[index];
	}
	map.surfaces[wall_left].first_edge_index = vertical[0];
	map.surfaces[wall_right].first_edge_index = vertical[floor_count];
}

/* ------------------------------------------------------------------ */
/* the tests                                                           */
/* ------------------------------------------------------------------ */

int main()
{
	const int k_floor_count = 4;

	TestMap map;
	BuildCorridor(map, k_floor_count);

	BuildInput input;
	input.surfaces = map.surfaces.empty() ? NULL : &map.surfaces[0];
	input.surface_count = static_cast<long>(map.surfaces.size());
	input.edges = map.edges.empty() ? NULL : &map.edges[0];
	input.edge_count = static_cast<long>(map.edges.size());
	input.vertices = map.vertices.empty() ? NULL : &map.vertices[0];
	input.vertex_count = static_cast<long>(map.vertices.size());
	input.planes = map.planes.empty() ? NULL : &map.planes[0];
	input.plane_count = static_cast<long>(map.planes.size());

	Graph graph;
	graph.Build(input);

	printf("the pathfinder's test: a corridor of %d floors\n", k_floor_count);

	/* the graph */
	Check(graph.SurfaceCount() == static_cast<long>(map.surfaces.size()), "the graph has every surface");
	Check(graph.EdgeCount() == static_cast<long>(map.edges.size()), "the graph has every edge");
	Check(graph.VertexCount() == static_cast<long>(map.vertices.size()), "the graph has every vertex");

	for(int index = 0; index < k_floor_count; index++)
	{
		Check(graph.SurfaceIsWalkable(index), "a floor is walkable");
		Check(graph.GetSurface(index).vertices.size() == 4, "a floor is a quadrilateral");
	}
	for(int index = k_floor_count; index < graph.SurfaceCount(); index++)
	{
		Check(!graph.SurfaceIsWalkable(index), "a wall is not walkable");
	}

	Check((graph.PathfindingFlags(0) & (1 << opence_bots_pathfinding_surface_walkable_bit)) != 0,
		"a floor's pathfinding surface says walkable");
	Check((graph.PathfindingFlags(k_floor_count) & (1 << opence_bots_pathfinding_surface_walkable_bit)) == 0,
		"a wall's pathfinding surface does not say walkable");

	/* the search: from the first floor to the last */
	struct opence_bots_path_step nodes[OPENCE_BOTS_PATH_MAXIMUM_NODES];
	float start[3] = { 5.0f, 5.0f, 0.0f };
	float destination[3] = { 5.0f + (k_floor_count - 1) * 10.0f, 5.0f, 0.0f };
	float closest[3] = { 0.0f, 0.0f, 0.0f };

	const long node_count = graph.Search(
		0,
		k_floor_count - 1,
		start,
		destination,
		1.0f,
		NULL,
		0,
		nodes,
		OPENCE_BOTS_PATH_MAXIMUM_NODES,
		closest);

	Check(node_count == k_floor_count, "the search found the way through the corridor");
	if(node_count == k_floor_count)
	{
		bool in_order = true;
		for(long index = 0; index < node_count; index++)
		{
			if(nodes[index].surface_index != index)
				in_order = false;
		}
		Check(in_order, "the path goes through every floor, in order");

		/* the path enters the second floor at the edge it shares with the
		   first (at x = 10) */
		Check(nodes[1].point[0] > 9.0f && nodes[1].point[0] < 11.0f,
			"the path enters the second floor at the edge between them");
	}

	/* the search: no way to a wall */
	const long wall_count = graph.Search(
		0,
		k_floor_count,
		start,
		destination,
		1.0f,
		NULL,
		0,
		nodes,
		OPENCE_BOTS_PATH_MAXIMUM_NODES,
		closest);
	Check(wall_count > 0 && nodes[wall_count - 1].surface_index != k_floor_count,
		"the search does not reach a wall");

	/* the search: the bots' closed surfaces are not walked on */
	std::vector<unsigned char> walkable(static_cast<size_t>(graph.SurfaceCount()), 0);
	for(long index = 0; index < graph.SurfaceCount(); index++)
	{
		walkable[index] = graph.PathfindingFlags(index);
	}
	walkable[1] &= static_cast<unsigned char>(~(1 << opence_bots_pathfinding_surface_walkable_bit));

	const long closed_count = graph.Search(
		0,
		k_floor_count - 1,
		start,
		destination,
		1.0f,
		&walkable[0],
		static_cast<long>(walkable.size()),
		nodes,
		OPENCE_BOTS_PATH_MAXIMUM_NODES,
		closest);
	Check(closed_count > 0 && nodes[closed_count - 1].surface_index != k_floor_count - 1,
		"the search walks around a surface the bots closed");

	/* the search: the point of entry is nearer the goal on a long edge */
	{
		float offset_destination[3] = { 5.0f + (k_floor_count - 1) * 10.0f, 8.0f, 0.0f };

		const long offset_count = graph.Search(
			0,
			k_floor_count - 1,
			start,
			offset_destination,
			1.0f,
			NULL,
			0,
			nodes,
			OPENCE_BOTS_PATH_MAXIMUM_NODES,
			closest);

		Check(offset_count == k_floor_count, "the search found the way with the goal to one side");
		if(offset_count == k_floor_count)
		{
			Check(nodes[1].point[0] > 9.0f && nodes[1].point[0] < 11.0f &&
				nodes[1].point[1] > 7.0f && nodes[1].point[1] < 9.0f,
				"the path enters the second floor nearer the goal");
		}
	}

	/* the smoothing: the path's steps become the points a bot walks to */
	struct opence_bots_path_step raw_steps[OPENCE_BOTS_PATH_MAXIMUM_NODES];
	struct opence_bots_path_step smoothed_steps[4];
	int finishes = 0;

	/* the raw steps, as OpenCE's path code makes them: every step's point
	   is where the path crosses to the next surface, and the last step's
	   point is the goal itself */
	for(int index = 0; index < k_floor_count; index++)
	{
		raw_steps[index].surface_index = index;
		if(index + 1 < k_floor_count)
		{
			raw_steps[index].point[0] = nodes[index + 1].point[0];
			raw_steps[index].point[1] = nodes[index + 1].point[1];
			raw_steps[index].point[2] = nodes[index + 1].point[2];
		}
		else
		{
			raw_steps[index].point[0] = destination[0];
			raw_steps[index].point[1] = destination[1];
			raw_steps[index].point[2] = destination[2];
		}
	}

	const long smoothed_count = graph.Smooth(
		start,
		0,
		raw_steps,
		k_floor_count,
		1.0f,
		smoothed_steps,
		4,
		&finishes);

	Check(smoothed_count > 0, "the path was smoothed");
	Check(finishes != 0, "the smoothed path ends at the goal");
	if(smoothed_count > 0)
	{
		Check(smoothed_steps[smoothed_count - 1].point[0] == destination[0] &&
			smoothed_steps[smoothed_count - 1].point[1] == destination[1],
			"the last smoothed step is the goal");

		/* the steps are inside the floors they are on */
		bool inside = true;
		for(long index = 0; index < smoothed_count; index++)
		{
			const long surface_index = smoothed_steps[index].surface_index;
			const float x = smoothed_steps[index].point[0];
			const float y = smoothed_steps[index].point[1];
			const float floor_x = static_cast<float>(surface_index) * 10.0f;

			if(x < floor_x + 0.5f || x > floor_x + 9.5f || y < 0.5f || y > 9.5f)
				inside = false;
		}
		Check(inside, "the smoothed steps are inside the floors they are on");
	}

	/* the smoothing: a goal the straight way does not reach keeps the corner,
	   and a path with more steps than the bots walk to at once is cut */
	{
		struct opence_bots_path_step cut_raw_steps[3];
		struct opence_bots_path_step cut_smoothed_steps[1];
		int cut_finishes = 1;

		/* the goal is off the floors (the search came as close as it could) */
		const float off_goal[3] = { 30.0f, 15.0f, 0.0f };

		cut_raw_steps[0].surface_index = 0;
		cut_raw_steps[0].point[0] = 10.0f;
		cut_raw_steps[0].point[1] = 5.0f;
		cut_raw_steps[0].point[2] = 0.0f;
		cut_raw_steps[1].surface_index = 1;
		cut_raw_steps[1].point[0] = 20.0f;
		cut_raw_steps[1].point[1] = 5.0f;
		cut_raw_steps[1].point[2] = 0.0f;
		cut_raw_steps[2].surface_index = 2;
		cut_raw_steps[2].point[0] = off_goal[0];
		cut_raw_steps[2].point[1] = off_goal[1];
		cut_raw_steps[2].point[2] = off_goal[2];

		const long cut_count = graph.Smooth(
			start,
			0,
			cut_raw_steps,
			3,
			1.0f,
			cut_smoothed_steps,
			4,
			&cut_finishes);

		Check(cut_count == 2, "the corner the straight way does not reach is kept");
		Check(cut_finishes != 0, "the path that keeps the corner still ends at the goal");

		/* the same path, cut at the limit the bots walk to at once */
		int cut_at_limit_finishes = 1;
		const long limited_count = graph.Smooth(
			start,
			0,
			cut_raw_steps,
			3,
			1.0f,
			cut_smoothed_steps,
			1,
			&cut_at_limit_finishes);

		Check(limited_count == 1, "the path is cut at the limit");
		Check(cut_at_limit_finishes == 0, "a cut path does not finish");
	}

	printf("%s\n", g_failures == 0 ? "the pathfinder's test: all good" : "the pathfinder's test: FAILED");
	printf("the failures: %d\n", g_failures);

	return g_failures == 0 ? 0 : 1;
}
