/*
 * OpenCE bots -> OpenSauce: the pathfinder's core.
 *
 * The graph over a map's collision BSP, the search over it and the
 * smoothing of the path it finds, with no dependency on the engine: the
 * core is fed the map's collision BSP in the neutral elements of
 * opence_bots_path.h and answers the searches.
 *
 * It is a header on purpose: the pathfinder that talks to the engine
 * (opence_bots_pathfinder.cpp) and the test program that proves the
 * algorithm (opence_bots_pathfinder_test.cpp) are the same code.
 *
 * The graph:
 *
 *  - A collision surface is a node. The surfaces a biped may stand on
 *    are the walkable ones: the ones whose plane is level enough (the
 *    plane's normal, turned to the side the surface faces, points up).
 *    The rest (walls, ceilings, the steep faces) are not.
 *
 *  - Two surfaces are linked when they share an edge of the BSP: the
 *    edge's ring around a surface is walked the way the game's own
 *    collision code walks it (the edge's forward and reverse links, and
 *    the two surfaces on its sides).
 *
 * The search is an A* over that graph: the cost of a step is the
 * distance between the points where the path enters the surfaces, and
 * the estimate is the distance from there to the goal. The point where
 * the path enters a surface is on the edge the path crossed, in the
 * middle of it, or nearer the goal when the edge is long.
 *
 * The smoothing turns the path's crossings into the few points a bot
 * walks to: each crossing is pulled inside the surface it enters (so
 * that the bot does not walk along the edge), and the corners the path
 * does not need are taken off (when the straight way from one point to
 * another stays on the path's own surfaces).
 */
#ifndef OPENCE_BOTS_PATHFINDER_CORE_HPP
#define OPENCE_BOTS_PATHFINDER_CORE_HPP

#include "opence_bots_path.h"

#include <algorithm>
#include <float.h>
#include <math.h>
#include <vector>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Path
			{
				struct Point3
				{
					float x, y, z;
				};

				struct Plane
				{
					float i, j, k, d;
				};

				/* the map's collision BSP, in the neutral elements */
				struct BuildInput
				{
					const struct opence_bots_bsp_surface* surfaces;
					long surface_count;
					const struct opence_bots_bsp_edge* edges;
					long edge_count;
					const struct opence_bots_bsp_vertex* vertices;
					long vertex_count;
					const Plane* planes;
					long plane_count;
				};

				class Graph
				{
				public:
					struct Surface
					{
						int first_edge;
						int plane_designator;
						unsigned char flags;
						unsigned char breakable_surface_index;
						short material_index;

						/* whether a biped may stand on it, and its polygon */
						bool walkable;
						Point3 centroid;
						std::vector<Point3> vertices;

						/* the surfaces it shares an edge with, and the edge itself */
						struct Link
						{
							int surface_index;
							int edge_index;
						};
						std::vector<Link> links;
					};

					struct Edge
					{
						int vertex_indices[2];
						int edge_indices[2];
						int surface_indices[2];
					};

					struct Vertex
					{
						Point3 point;
						int first_edge;
					};

					/* the most edges a surface's ring may have (the retail rings
					   have from 3 to 8) */
					static const int k_maximum_edges_per_surface = 64;

					Graph() : m_token(0) {}

					void Clear();

					/* the map's collision BSP, made (again) */
					void Build(const BuildInput& input);

					/* the map's BSP, as a token: it changes whenever the map's BSP
					   does */
					unsigned long Token() const { return m_token; }

					long SurfaceCount() const { return static_cast<long>(m_surfaces.size()); }
					long EdgeCount() const { return static_cast<long>(m_edges.size()); }
					long VertexCount() const { return static_cast<long>(m_vertices.size()); }

					const Surface& GetSurface(long surface_index) const { return m_surfaces[surface_index]; }
					const Edge& GetEdge(long edge_index) const { return m_edges[edge_index]; }
					const Vertex& GetVertex(long vertex_index) const { return m_vertices[vertex_index]; }

					/* whether a biped may stand on the surface */
					bool SurfaceIsWalkable(long surface_index) const;

					/* the walkability of the surface, in the bytes OpenCE's path
					   code reads it out of */
					unsigned char PathfindingFlags(long surface_index) const;

					/* Searches the collision BSP from a surface to another one.
					   The nodes written are the path's surfaces, from the start to
					   the surface the search reached, each with the point the path
					   enters it by. The walkability of a surface is read out of the
					   walkable_surfaces bytes (the bots' own copy of them, with the
					   surfaces they closed cleared), so the search walks where the
					   bots may walk. Returns the number of nodes written, 0 when
					   there is no way. */
					long Search(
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

					/* Smooths a path: the raw steps (the points where the path
					   crosses between surfaces) become the few points the bot walks
					   to, each pulled inside the surface it is in and with the
					   corners the path does not need taken off. Returns the number
					   of steps written. The path finishes (it ends at the goal) when
					   *path_finishes is set. */
					long Smooth(
						float const* start_point,
						long start_surface_index,
						struct opence_bots_path_step const* raw_steps,
						long raw_step_count,
						float pathfinding_radius,
						struct opence_bots_path_step* smoothed_steps,
						long maximum_smoothed_steps,
						int* path_finishes);

				private:
					/* the search's heap: the surfaces, the cheapest first. The
					   key is kept with the item (the costs change as the search
					   goes), and an item whose key is no longer the best is
					   thrown away when it comes up. */
					class SearchHeap
					{
					public:
						struct Item
						{
							float priority;
							int surface_index;
						};

						bool Empty() const { return m_items.empty(); }

						void Push(float priority, int surface_index)
						{
							Item item;
							item.priority = priority;
							item.surface_index = surface_index;

							m_items.push_back(item);

							int child = static_cast<int>(m_items.size()) - 1;
							while(child > 0)
							{
								const int parent = (child - 1) / 2;
								if(m_items[parent].priority <= m_items[child].priority)
									break;

								Swap(parent, child);
								child = parent;
							}
						}

						Item Pop()
						{
							const Item result = m_items[0];
							const Item last = m_items.back();
							m_items.pop_back();

							if(!m_items.empty())
							{
								m_items[0] = last;

								int parent = 0;
								for(;;)
								{
									const int left = parent * 2 + 1;
									const int right = left + 1;
									int smallest = parent;

									if(left < static_cast<int>(m_items.size()) &&
										m_items[left].priority < m_items[smallest].priority)
									{
										smallest = left;
									}
									if(right < static_cast<int>(m_items.size()) &&
										m_items[right].priority < m_items[smallest].priority)
									{
										smallest = right;
									}
									if(smallest == parent)
										break;

									Swap(parent, smallest);
									parent = smallest;
								}
							}

							return result;
						}

					private:
						void Swap(int left, int right)
						{
							const Item item = m_items[left];
							m_items[left] = m_items[right];
							m_items[right] = item;
						}

						std::vector<Item> m_items;
					};

					static float Distance3(const Point3& a, const Point3& b)
					{
						const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;

						return sqrtf(dx * dx + dy * dy + dz * dz);
					}

					static float Distance2(float ax, float ay, float bx, float by)
					{
						const float dx = ax - bx, dy = ay - by;

						return sqrtf(dx * dx + dy * dy);
					}

					/* whether a point is on a surface (in its plane, seen from
					   above: the surfaces are convex, so the crosses of its edges
					   all have the same sign) */
					static bool PointOnSurface(const Surface& surface, float x, float y)
					{
						const size_t count = surface.vertices.size();
						if(count < 3)
							return false;

						float sign = 0.0f;
						for(size_t index = 0; index < count; index++)
						{
							const Point3& a = surface.vertices[index];
							const Point3& b = surface.vertices[(index + 1) % count];
							const float cross = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);

							if(cross > 0.001f)
							{
								if(sign < 0.0f)
									return false;
								sign = 1.0f;
							}
							else if(cross < -0.001f)
							{
								if(sign > 0.0f)
									return false;
								sign = -1.0f;
							}
						}

						return true;
					}

					/* the surface's plane, turned to the side the surface faces: the
					   designator's sign says which side of the plane the surface is
					   on, and the plane's normal points away from it */
					bool SurfacePlane(const Surface& surface, Plane& plane) const;

					/* the surface's ring of edges, as the polygon's points: the
					   edge's side that the surface is on (the first one is the left
					   surface, the second the right), and that side's vertex and next
					   edge */
					void BuildSurfacePolygon(Surface& surface, int surface_index);

					/* the surfaces the surface shares an edge with */
					void BuildSurfaceLinks(Surface& surface, int surface_index);

					/* the point where the path enters a surface: on the edge it
					   crossed, in the middle of it, or nearer the goal when the edge
					   is long */
					void EntryPointOnEdge(int edge_index, const Point3& destination, float radius, Point3& entry) const;

					/* the point pulled inside the surface, away from its edge: the bot
					   does not walk along the edge, but into the surface */
					void PullInsideSurface(int surface_index, Point3& point, float radius) const;

					/* whether the straight way from one point to another stays on the
					   path's own surfaces (and so on ground the bot may walk on) */
					bool SegmentIsClear(const Point3& from, const std::vector<int>& surfaces, const Point3& to) const;

					std::vector<Surface> m_surfaces;
					std::vector<Edge> m_edges;
					std::vector<Vertex> m_vertices;
					std::vector<Plane> m_planes;
					unsigned long m_token;
				};

				/* ------------------------------------------------------------------ */
				/* the small geometry                                                    */
				/* ------------------------------------------------------------------ */

				inline void Graph::Clear()
				{
					m_surfaces.clear();
					m_edges.clear();
					m_vertices.clear();
					m_planes.clear();
					m_token++;
				}

				inline bool Graph::SurfacePlane(const Surface& surface, Plane& plane) const
				{
					const int plane_index = surface.plane_designator & 0x7FFFFFFF;
					if(plane_index < 0 || plane_index >= static_cast<int>(m_planes.size()))
						return false;

					const Plane& source = m_planes[plane_index];
					plane.i = source.i;
					plane.j = source.j;
					plane.k = source.k;
					plane.d = source.d;

					if(surface.plane_designator < 0)
					{
						plane.i = -plane.i;
						plane.j = -plane.j;
						plane.k = -plane.k;
						plane.d = -plane.d;
					}

					return true;
				}

				inline void Graph::BuildSurfacePolygon(Surface& surface, int surface_index)
				{
					surface.vertices.clear();

					const int edge_count = static_cast<int>(m_edges.size());
					int edge_index = surface.first_edge;
					int walked = 0;

					while(edge_index >= 0 && edge_index < edge_count && walked < k_maximum_edges_per_surface)
					{
						const Edge& edge = m_edges[edge_index];
						int side;

						if(edge.surface_indices[1] == surface_index)
							side = 1;
						else if(edge.surface_indices[0] == surface_index)
							side = 0;
						else
							break;	/* the edge is not this surface's */

						const int vertex_index = edge.vertex_indices[side];
						if(vertex_index < 0 || vertex_index >= static_cast<int>(m_vertices.size()))
							break;

						surface.vertices.push_back(m_vertices[vertex_index].point);

						const int next_edge_index = edge.edge_indices[side];
						walked++;
						if(next_edge_index == edge_index)
							break;	/* the edge points at itself */

						edge_index = next_edge_index;
						if(edge_index == surface.first_edge)
							break;	/* the ring is closed */
					}

					/* the middle of the polygon */
					surface.centroid.x = surface.centroid.y = surface.centroid.z = 0.0f;
					if(!surface.vertices.empty())
					{
						for(size_t index = 0; index < surface.vertices.size(); index++)
						{
							surface.centroid.x += surface.vertices[index].x;
							surface.centroid.y += surface.vertices[index].y;
							surface.centroid.z += surface.vertices[index].z;
						}

						const float count = static_cast<float>(surface.vertices.size());
						surface.centroid.x /= count;
						surface.centroid.y /= count;
						surface.centroid.z /= count;
					}
				}

				inline void Graph::BuildSurfaceLinks(Surface& surface, int surface_index)
				{
					surface.links.clear();

					const int edge_count = static_cast<int>(m_edges.size());
					int edge_index = surface.first_edge;
					int walked = 0;

					while(edge_index >= 0 && edge_index < edge_count && walked < k_maximum_edges_per_surface)
					{
						const Edge& edge = m_edges[edge_index];
						int side;

						if(edge.surface_indices[1] == surface_index)
							side = 1;
						else if(edge.surface_indices[0] == surface_index)
							side = 0;
						else
							break;	/* the edge is not this surface's */

						const int adjacent_surface_index = edge.surface_indices[!side];
						if(adjacent_surface_index >= 0 && adjacent_surface_index < static_cast<int>(m_surfaces.size()))
						{
							Surface::Link link;
							link.surface_index = adjacent_surface_index;
							link.edge_index = edge_index;
							surface.links.push_back(link);
						}

						const int next_edge_index = edge.edge_indices[side];
						walked++;
						if(next_edge_index == edge_index)
							break;

						edge_index = next_edge_index;
						if(edge_index == surface.first_edge)
							break;	/* the ring is closed */
					}
				}

				inline void Graph::Build(const BuildInput& input)
				{
					Clear();

					m_planes.resize(input.plane_count > 0 ? input.plane_count : 0);
					for(long index = 0; index < input.plane_count; index++)
					{
						m_planes[index].i = input.planes[index].i;
						m_planes[index].j = input.planes[index].j;
						m_planes[index].k = input.planes[index].k;
						m_planes[index].d = input.planes[index].d;
					}

					m_vertices.resize(input.vertex_count > 0 ? input.vertex_count : 0);
					for(long index = 0; index < input.vertex_count; index++)
					{
						Vertex& target = m_vertices[index];
						target.point.x = input.vertices[index].point[0];
						target.point.y = input.vertices[index].point[1];
						target.point.z = input.vertices[index].point[2];
						target.first_edge = input.vertices[index].first_edge_index;
					}

					m_edges.resize(input.edge_count > 0 ? input.edge_count : 0);
					for(long index = 0; index < input.edge_count; index++)
					{
						Edge& target = m_edges[index];
						for(int side = 0; side < 2; side++)
						{
							target.vertex_indices[side] = input.edges[index].vertex_indices[side];
							target.edge_indices[side] = input.edges[index].edge_indices[side];
							target.surface_indices[side] = input.edges[index].surface_indices[side];
						}
					}

					m_surfaces.resize(input.surface_count > 0 ? input.surface_count : 0);
					for(long index = 0; index < input.surface_count; index++)
					{
						Surface& surface = m_surfaces[index];
						surface.plane_designator = input.surfaces[index].plane_designator;
						surface.first_edge = static_cast<int>(input.surfaces[index].first_edge_index);
						surface.flags = input.surfaces[index].flags;
						surface.breakable_surface_index = input.surfaces[index].breakable_surface_index;
						surface.material_index = input.surfaces[index].material_index;
						surface.walkable = false;

						BuildSurfacePolygon(surface, static_cast<int>(index));
						BuildSurfaceLinks(surface, static_cast<int>(index));

						Plane plane;
						if(SurfacePlane(surface, plane))
						{
							surface.walkable = plane.k >= 0.5f && surface.vertices.size() >= 3;
						}
					}
				}

				inline bool Graph::SurfaceIsWalkable(long surface_index) const
				{
					if(surface_index < 0 || surface_index >= static_cast<long>(m_surfaces.size()))
						return false;

					return m_surfaces[surface_index].walkable;
				}

				inline unsigned char Graph::PathfindingFlags(long surface_index) const
				{
					if(surface_index < 0 || surface_index >= static_cast<long>(m_surfaces.size()))
						return 0;

					const Surface& surface = m_surfaces[surface_index];

					unsigned char flags = 0;
					if(surface.walkable)
					{
						flags |= static_cast<unsigned char>(1 << opence_bots_pathfinding_surface_walkable_bit);
					}

					/* a breakable surface: the game breaks it, the bots may not walk
					   on it once it is broken (the state of the broken ones is not
					   known here, so it is left to the search) */
					if((surface.flags & (1 << 3)) != 0)
					{
						flags |= static_cast<unsigned char>(1 << opence_bots_pathfinding_surface_breakable_bit);
					}

					return flags;
				}

				/* ------------------------------------------------------------------ */
				/* the search                                                            */
				/* ------------------------------------------------------------------ */

				inline void Graph::EntryPointOnEdge(int edge_index, const Point3& destination, float radius, Point3& entry) const
				{
					const Edge& edge = m_edges[edge_index];
					const int start_vertex_index = edge.vertex_indices[0];
					const int end_vertex_index = edge.vertex_indices[1];

					if(start_vertex_index < 0 || start_vertex_index >= static_cast<int>(m_vertices.size()) ||
						end_vertex_index < 0 || end_vertex_index >= static_cast<int>(m_vertices.size()))
					{
						entry = destination;
						return;
					}

					const Point3& base = m_vertices[start_vertex_index].point;
					const Point3& end = m_vertices[end_vertex_index].point;
					const float dx = end.x - base.x, dy = end.y - base.y, dz = end.z - base.z;
					const float length_squared = dx * dx + dy * dy + dz * dz;

					float t = 0.5f;
					if(length_squared > 16.0f && length_squared > (2.0f * radius) * (2.0f * radius))
					{
						const float length = sqrtf(length_squared);
						const float to_destination = (destination.x - base.x) * dx +
							(destination.y - base.y) * dy + (destination.z - base.z) * dz;

						t = to_destination / length_squared;

						const float margin = radius / length;
						if(t < margin)
							t = margin;
						if(t > 1.0f - margin)
							t = 1.0f - margin;
					}

					entry.x = base.x + dx * t;
					entry.y = base.y + dy * t;
					entry.z = base.z + dz * t;
				}

				inline long Graph::Search(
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
					const long surface_count = static_cast<long>(m_surfaces.size());
					if(surface_count <= 0 || !nodes || maximum_nodes <= 0 || !start_point || !destination_point)
						return 0;

					if(start_surface_index < 0 || start_surface_index >= surface_count)
						return 0;

					Point3 start;
					start.x = start_point[0];
					start.y = start_point[1];
					start.z = start_point[2];

					Point3 destination;
					destination.x = destination_point[0];
					destination.y = destination_point[1];
					destination.z = destination_point[2];

					/* the search's own state, one entry per surface */
					std::vector<float> costs(surface_count, FLT_MAX);
					std::vector<float> estimates(surface_count, FLT_MAX);
					std::vector<int> parents(surface_count, -1);
					std::vector<Point3> entries(surface_count);
					std::vector<char> closed(surface_count, 0);

					costs[start_surface_index] = 0.0f;
					entries[start_surface_index] = start;

					SearchHeap heap;
					const float start_estimate = Distance3(start, destination);
					estimates[start_surface_index] = start_estimate;
					heap.Push(start_estimate, static_cast<int>(start_surface_index));

					int reached = -1;
					float closest_distance = FLT_MAX;

					while(!heap.Empty())
					{
						const SearchHeap::Item item = heap.Pop();
						const int current = item.surface_index;

						if(current < 0 || current >= surface_count || closed[current])
							continue;

						/* the item's key is no longer the best one for the surface:
						   a cheaper way to it was found since it was put in */
						if(item.priority > estimates[current] + 0.001f)
							continue;

						closed[current] = 1;

						const Point3& current_entry = entries[current];
						const float distance = Distance3(current_entry, destination);
						if(distance < closest_distance)
						{
							closest_distance = distance;
							reached = current;
						}

						if(current == destination_surface_index)
						{
							reached = current;
							break;
						}

						const Surface& surface = m_surfaces[current];
						for(size_t link_index = 0; link_index < surface.links.size(); link_index++)
						{
							const Surface::Link& link = surface.links[link_index];
							const int adjacent = link.surface_index;

							if(adjacent < 0 || adjacent >= surface_count)
								continue;

							/* the surface itself (an edge with the same
							   surface on its two sides) */
							if(adjacent == current)
								continue;

							/* the bots' own copy of the walkable surfaces: the ones
							   they closed (a machine in the way, no room above them)
							   are not walkable any more */
							if(walkable_surfaces && adjacent < walkable_surface_count)
							{
								if((walkable_surfaces[adjacent] &
									(1 << opence_bots_pathfinding_surface_walkable_bit)) == 0)
								{
									continue;
								}
							}
							else if(!m_surfaces[adjacent].walkable)
							{
								continue;
							}

							Point3 entry;
							EntryPointOnEdge(link.edge_index, destination, pathfinding_radius, entry);

							const float new_cost = costs[current] + Distance3(current_entry, entry);
							if(new_cost >= costs[adjacent])
								continue;

							costs[adjacent] = new_cost;
							parents[adjacent] = current;
							entries[adjacent] = entry;
							closed[adjacent] = 0;

							const float estimate = new_cost + Distance3(entry, destination);
							estimates[adjacent] = estimate;

							heap.Push(estimate, adjacent);
						}
					}

					if(reached < 0)
					{
						if(closest_point)
						{
							closest_point[0] = start.x;
							closest_point[1] = start.y;
							closest_point[2] = start.z;
						}
						return 0;
					}

					/* the path, from the start to the surface the search reached */
					std::vector<int> chain;
					for(int surface_index = reached; surface_index >= 0; surface_index = parents[surface_index])
					{
						chain.push_back(surface_index);
						if(chain.size() > static_cast<size_t>(maximum_nodes))
							break;
					}

					std::reverse(chain.begin(), chain.end());

					/* the path is longer than the search holds: the bot walks the
					   first part of it and searches again from there */
					long count = static_cast<long>(chain.size());
					if(count > maximum_nodes)
						count = maximum_nodes;

					for(long index = 0; index < count; index++)
					{
						const int surface_index = chain[index];

						nodes[index].surface_index = surface_index;
						nodes[index].point[0] = entries[surface_index].x;
						nodes[index].point[1] = entries[surface_index].y;
						nodes[index].point[2] = entries[surface_index].z;
					}

					if(closest_point)
					{
						const int last = chain[count - 1];
						closest_point[0] = entries[last].x;
						closest_point[1] = entries[last].y;
						closest_point[2] = entries[last].z;
					}

					return count;
				}

				/* ------------------------------------------------------------------ */
				/* the smoothing                                                         */
				/* ------------------------------------------------------------------ */

				inline void Graph::PullInsideSurface(int surface_index, Point3& point, float radius) const
				{
					if(surface_index < 0 || surface_index >= static_cast<long>(m_surfaces.size()))
						return;

					const Surface& surface = m_surfaces[surface_index];
					if(surface.vertices.size() < 3)
						return;

					const float dx = surface.centroid.x - point.x;
					const float dy = surface.centroid.y - point.y;
					const float distance = sqrtf(dx * dx + dy * dy);
					if(distance < 0.001f)
						return;

					float move = radius;
					if(move > distance * 0.5f)
						move = distance * 0.5f;

					point.x += dx / distance * move;
					point.y += dy / distance * move;
				}

				inline bool Graph::SegmentIsClear(const Point3& from, const std::vector<int>& surfaces, const Point3& to) const
				{
					const float length = Distance2(from.x, from.y, to.x, to.y);
					int samples = static_cast<int>(length / 0.5f) + 1;
					if(samples < 2)
						samples = 2;
					if(samples > 64)
						samples = 64;

					for(int sample = 1; sample < samples; sample++)
					{
						const float t = static_cast<float>(sample) / static_cast<float>(samples - 1);
						const float x = from.x + (to.x - from.x) * t;
						const float y = from.y + (to.y - from.y) * t;

						bool on_a_surface = false;
						for(size_t index = 0; index < surfaces.size() && !on_a_surface; index++)
						{
							const int surface_index = surfaces[index];
							if(surface_index < 0 || surface_index >= static_cast<long>(m_surfaces.size()))
								continue;

							if(PointOnSurface(m_surfaces[surface_index], x, y))
								on_a_surface = true;
						}

						if(!on_a_surface)
							return false;
					}

					return true;
				}

				inline long Graph::Smooth(
					float const* start_point,
					long start_surface_index,
					struct opence_bots_path_step const* raw_steps,
					long raw_step_count,
					float pathfinding_radius,
					struct opence_bots_path_step* smoothed_steps,
					long maximum_smoothed_steps,
					int* path_finishes)
				{
					if(path_finishes)
						*path_finishes = 0;

					if(!raw_steps || raw_step_count <= 0 || !smoothed_steps || maximum_smoothed_steps <= 0 || !start_point)
						return 0;

					if(raw_step_count == 1)
					{
						smoothed_steps[0] = raw_steps[0];
						if(path_finishes)
							*path_finishes = 1;
						return 1;
					}

					/* the points the bot walks to: every crossing pulled inside the
					   surface the path enters, and the goal itself */
					struct Waypoint
					{
						long surface_index;
						long step_index;
						Point3 point;
					};
					std::vector<Waypoint> waypoints;

					for(long index = 0; index + 1 < raw_step_count; index++)
					{
						Waypoint waypoint;
						waypoint.surface_index = raw_steps[index + 1].surface_index;
						waypoint.step_index = index + 1;
						waypoint.point.x = raw_steps[index].point[0];
						waypoint.point.y = raw_steps[index].point[1];
						waypoint.point.z = raw_steps[index].point[2];

						PullInsideSurface(static_cast<int>(waypoint.surface_index), waypoint.point, pathfinding_radius);

						waypoints.push_back(waypoint);
					}

					{
						Waypoint waypoint;
						waypoint.surface_index = raw_steps[raw_step_count - 1].surface_index;
						waypoint.step_index = raw_step_count - 1;
						waypoint.point.x = raw_steps[raw_step_count - 1].point[0];
						waypoint.point.y = raw_steps[raw_step_count - 1].point[1];
						waypoint.point.z = raw_steps[raw_step_count - 1].point[2];

						waypoints.push_back(waypoint);
					}

					/* the corners the path does not need are taken off: a point is
					   left out when the straight way from where the bot is to the
					   point after it stays on the path's own surfaces */
					std::vector<Waypoint> result;
					Point3 current;
					current.x = start_point[0];
					current.y = start_point[1];
					current.z = start_point[2];

					long current_step_index = 0;
					size_t index = 0;
					while(index < waypoints.size())
					{
						bool skipped = false;

						if(index + 1 < waypoints.size())
						{
							std::vector<int> surfaces;
							for(long step = current_step_index;
								step <= waypoints[index + 1].step_index && step < raw_step_count;
								step++)
							{
								surfaces.push_back(static_cast<int>(raw_steps[step].surface_index));
							}

							if(SegmentIsClear(current, surfaces, waypoints[index + 1].point))
							{
								skipped = true;
								++index;
							}
						}

						if(!skipped)
						{
							result.push_back(waypoints[index]);
							current = waypoints[index].point;
							current_step_index = waypoints[index].step_index;
							++index;
						}
					}

					long count = static_cast<long>(result.size());

					if(count > maximum_smoothed_steps)
					{
						/* the path is longer than the bots walk to at once: they
						   search again from there */
						count = maximum_smoothed_steps;
					}

					/* the path ends at the goal only when every point of it was
					   kept */
					const bool finishes = (count == static_cast<long>(result.size()));

					for(long step = 0; step < count; step++)
					{
						smoothed_steps[step].surface_index = result[step].surface_index;
						smoothed_steps[step].point[0] = result[step].point.x;
						smoothed_steps[step].point[1] = result[step].point.y;
						smoothed_steps[step].point[2] = result[step].point.z;
					}

					if(path_finishes && finishes)
						*path_finishes = 1;

					return count;
				}
			};
		};
	};
};

#endif /* OPENCE_BOTS_PATHFINDER_CORE_HPP */
