/*
 * OpenCE bots -> OpenSauce: the native pathfinder.
 *
 * Halo CE 1.10's maps carry no pathfinding data (the 'sbsp' tag's
 * pathfinding_surfaces and pathfinding_edges blocks are empty), and the
 * stock AI navigates over the collision BSP instead. This file is that
 * navigation: it reads the live map's collision BSP, makes the graph of
 * it (opence_bots_pathfinder_core.hpp) and answers the searches the
 * OpenCE side asks for.
 *
 * The map's BSP is read in the game's own structures and handed to the
 * core in the neutral ones, field by field: nothing is cast onto
 * anything.
 */
#include "Common/Precompile.hpp"

#include <blamlib/Halo1/physics/collision_bsp_definitions.hpp>
#include <blamlib/Halo1/scenario/scenario.hpp>

#include "OpenCE/bots/opence_bots_path.h"
#include "OpenCE/bots/opence_bots_pathfinder_core.hpp"

#include <vector>

using Yelo::OpenCE::Bots::Path::BuildInput;
using Yelo::OpenCE::Bots::Path::Graph;
using Yelo::OpenCE::Bots::Path::Plane;

/* the map's collision BSP, and the graph made of it */
static Graph g_graph;
static const Yelo::TagGroups::collision_bsp* g_bsp = nullptr;
static const Yelo::TagGroups::scenario* g_scenario = nullptr;

/* the map's collision BSP, in the neutral elements the core is fed */
static void BuildGraph(const Yelo::TagGroups::scenario* scenario, const Yelo::TagGroups::collision_bsp* bsp)
{
	static std::vector<struct opence_bots_bsp_surface> surfaces;
	static std::vector<struct opence_bots_bsp_edge> edges;
	static std::vector<struct opence_bots_bsp_vertex> vertices;
	static std::vector<Plane> planes;

	g_bsp = bsp;
	g_scenario = scenario;

	if(!bsp)
	{
		g_graph.Clear();
		return;
	}

	surfaces.resize(bsp->surfaces.Count);
	for(int index = 0; index < bsp->surfaces.Count; index++)
	{
		const Yelo::TagGroups::collision_surface& source = bsp->surfaces[index];

		surfaces[index].plane_designator = source.plane;
		surfaces[index].first_edge_index = source.first_edge;
		surfaces[index].flags = source.flags;
		surfaces[index].breakable_surface_index = source.breakable_surface;
		surfaces[index].material_index = source.material;
	}

	edges.resize(bsp->edges.Count);
	for(int index = 0; index < bsp->edges.Count; index++)
	{
		const Yelo::TagGroups::collision_edge& source = bsp->edges[index];

		/* the game's edge: the two vertices, the two ways on from them, and the
		   two surfaces on its sides */
		edges[index].vertex_indices[0] = source.start_vertex;
		edges[index].vertex_indices[1] = source.end_vertex;
		edges[index].edge_indices[0] = source.forward_edge;
		edges[index].edge_indices[1] = source.reverse_edge;
		edges[index].surface_indices[0] = source.left_surface;
		edges[index].surface_indices[1] = source.right_surface;
	}

	vertices.resize(bsp->vertices.Count);
	for(int index = 0; index < bsp->vertices.Count; index++)
	{
		const Yelo::TagGroups::collision_vertex& source = bsp->vertices[index];

		vertices[index].point[0] = source.point.x;
		vertices[index].point[1] = source.point.y;
		vertices[index].point[2] = source.point.z;
		vertices[index].first_edge_index = source.first_edge;
	}

	planes.resize(bsp->planes.Count);
	for(int index = 0; index < bsp->planes.Count; index++)
	{
		const Yelo::real_plane3d& source = bsp->planes[index];

		planes[index].i = source.i;
		planes[index].j = source.j;
		planes[index].k = source.k;
		planes[index].d = source.d;
	}

	BuildInput input;
	input.surfaces = surfaces.empty() ? NULL : &surfaces[0];
	input.surface_count = static_cast<long>(surfaces.size());
	input.edges = edges.empty() ? NULL : &edges[0];
	input.edge_count = static_cast<long>(edges.size());
	input.vertices = vertices.empty() ? NULL : &vertices[0];
	input.vertex_count = static_cast<long>(vertices.size());
	input.planes = planes.empty() ? NULL : &planes[0];
	input.plane_count = static_cast<long>(planes.size());

	g_graph.Build(input);
}

/* the map's BSP, made (again) when the map's is another one */
static void EnsureGraph()
{
	const Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
	const Yelo::TagGroups::collision_bsp* bsp = Yelo::Scenario::CollisionBsp();

	/* the same map's BSP: the same scenario and the same BSP */
	if(bsp == g_bsp && scenario == g_scenario)
		return;

	BuildGraph(scenario, bsp);
}

/* ------------------------------------------------------------------ */
/* the boundary: the map's collision BSP and the pathfinder over it    */
/* ------------------------------------------------------------------ */

extern "C" long __cdecl opence_bots_bsp_surface_count(void)
{
	EnsureGraph();

	return g_graph.SurfaceCount();
}

extern "C" long __cdecl opence_bots_bsp_edge_count(void)
{
	EnsureGraph();

	return g_graph.EdgeCount();
}

extern "C" long __cdecl opence_bots_bsp_vertex_count(void)
{
	EnsureGraph();

	return g_graph.VertexCount();
}

extern "C" int __cdecl opence_bots_bsp_get_surface(long index, struct opence_bots_bsp_surface* surface)
{
	EnsureGraph();

	if(!surface || index < 0 || index >= g_graph.SurfaceCount())
		return 0;

	const Graph::Surface& source = g_graph.GetSurface(index);

	surface->plane_designator = source.plane_designator;
	surface->first_edge_index = source.first_edge;
	surface->flags = source.flags;
	surface->breakable_surface_index = source.breakable_surface_index;
	surface->material_index = source.material_index;

	return 1;
}

extern "C" int __cdecl opence_bots_bsp_get_edge(long index, struct opence_bots_bsp_edge* edge)
{
	EnsureGraph();

	if(!edge || index < 0 || index >= g_graph.EdgeCount())
		return 0;

	const Graph::Edge& source = g_graph.GetEdge(index);

	for(int side = 0; side < 2; side++)
	{
		edge->vertex_indices[side] = source.vertex_indices[side];
		edge->edge_indices[side] = source.edge_indices[side];
		edge->surface_indices[side] = source.surface_indices[side];
	}

	return 1;
}

extern "C" int __cdecl opence_bots_bsp_get_vertex(long index, struct opence_bots_bsp_vertex* vertex)
{
	EnsureGraph();

	if(!vertex || index < 0 || index >= g_graph.VertexCount())
		return 0;

	const Graph::Vertex& source = g_graph.GetVertex(index);

	vertex->point[0] = source.point.x;
	vertex->point[1] = source.point.y;
	vertex->point[2] = source.point.z;
	vertex->first_edge_index = source.first_edge;

	return 1;
}

extern "C" unsigned char __cdecl opence_bots_bsp_get_pathfinding_flags(long index)
{
	EnsureGraph();

	return g_graph.PathfindingFlags(index);
}

extern "C" unsigned long __cdecl opence_bots_bsp_token(void)
{
	EnsureGraph();

	return g_graph.Token();
}

extern "C" void __cdecl opence_bots_path_reset(void)
{
	/* the map's BSP is forgotten: the graph is made again the next time it
	   is asked for (with the new map's BSP) */
	g_bsp = nullptr;
	g_scenario = nullptr;
	g_graph.Clear();
}

extern "C" long __cdecl opence_bots_path_search(
	long start_surface_index,
	long destination_surface_index,
	float const* start_point,
	float const* destination_point,
	float pathfinding_radius,
	unsigned char const* walkable_surfaces,
	long walkable_surface_count,
	struct opence_bots_path_step* nodes,
	long maximum_nodes,
	float* closest_point)
{
	EnsureGraph();

	return g_graph.Search(
		start_surface_index,
		destination_surface_index,
		start_point,
		destination_point,
		pathfinding_radius,
		walkable_surfaces,
		walkable_surface_count,
		nodes,
		maximum_nodes,
		closest_point);
}

extern "C" long __cdecl opence_bots_path_smooth(
	float const* start_point,
	long start_surface_index,
	struct opence_bots_path_step const* raw_steps,
	long raw_step_count,
	float pathfinding_radius,
	struct opence_bots_path_step* smoothed_steps,
	long maximum_smoothed_steps,
	int* path_finishes)
{
	EnsureGraph();

	return g_graph.Smooth(
		start_point,
		start_surface_index,
		raw_steps,
		raw_step_count,
		pathfinding_radius,
		smoothed_steps,
		maximum_smoothed_steps,
		path_finishes);
}
