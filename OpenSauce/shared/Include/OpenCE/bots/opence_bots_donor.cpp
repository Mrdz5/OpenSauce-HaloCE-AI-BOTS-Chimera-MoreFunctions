/*
 * OpenCE bots -> OpenSauce: donor map reader (TAG_PACK_INJECTION_PLAN.md, T0/T1).
 *
 * READ ONLY. Parses CE 1.10 cache files dropped in <exe dir>\bots\donor_maps:
 *
 *   header (stock CE): +0 version 7, +4 file length, +C tag data offset,
 *                      +10 tag data size, +14 tag index offset, +18 count
 *                      +70 'yelo' signature on an OpenSauce .yelo
 *   tag index: 'tags' at +0 (stock) or +0x24 (OpenSauce layout), count at +0xC,
 *              s_cache_tag_instance (0x20 bytes): group +0, handle +0xC,
 *              name +0x10, base address +0x14 (data-relative pointers)
 *
 * magic = tag_data_address(0x40440000) - tag_data_offset; every pointer read
 * from a donor tag is translated with it before it is used. Nothing here is
 * written into the live tag heap: T2 will do that, after the plan's T1 review.
 */
#include "Common/Precompile.hpp"
#include "OpenCE/bots/opence_bots_donor.hpp"

#include "TagGroups/TagGroups.hpp"
#include <YeloLib/Halo1/open_sauce/blam_memory_upgrades.hpp>
#include <blamlib/Halo1/cache/cache_files_globals.hpp>
#include <blamlib/Halo1/cache/cache_files_structures.hpp>
#include <blamlib/memory/datum_index.hpp>

#include <windows.h>
#include <new>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Donor
			{
				static const unsigned long k_tag_data_address = 0x40440000UL;
				static const unsigned long k_max_tag_data_size = 128UL * 1024UL * 1024UL;
				static const unsigned long k_max_instances = 65536UL;
				static const long k_max_walk_tags = 2048L;

				static long g_biped_count = 0;
				static long g_weapon_count = 0;
				static std::vector<s_root> g_roots;
				static std::vector< std::vector<long> > g_root_deps;
				static std::vector<long> g_injected_bipeds;
				static std::vector<long> g_injected_weapons;
				static long g_injected_tag_bytes = 0;

				static char g_folder[MAX_PATH] = { 0 };
				static char g_log_path[MAX_PATH] = { 0 };

				/* our host DLL (dinput8.dll, or the process if renamed):
				   the donor folder is always relative to the loaded DLL */
				static HMODULE DonorModule()
				{
					static HMODULE module = GetModuleHandleA("dinput8.dll");
					return module ? module : GetModuleHandleA(NULL);
				}

				static bool FolderPath(char* output, size_t size)
				{
					char exe[MAX_PATH] = { 0 };
					DWORD length = GetModuleFileNameA(DonorModule(), exe, static_cast<DWORD>(sizeof(exe)));
					if(length == 0 || length >= sizeof(exe))
						return false;
					char* slash = strrchr(exe, '\\');
					if(slash)
						*slash = '\0';
					else
						exe[0] = '\0';
					if(strlen(exe) + 16 >= size)
						return false;
					strcpy_s(output, size, exe);
					strcat_s(output, size, "\\bots\\donor_maps");
					return true;
				}

				static void LogPath(char* output, size_t size)
				{
					char exe[MAX_PATH] = { 0 };
					DWORD length = GetModuleFileNameA(DonorModule(), exe, static_cast<DWORD>(sizeof(exe)));
					if(length == 0 || length >= sizeof(exe))
						length = 0;
					char* slash = strrchr(exe, '\\');
					if(slash)
						*slash = '\0';
					else
						exe[0] = '\0';
					strcpy_s(output, size, exe);
					/* §109: the boot logger is closed right after
					   "initialized"; the campaign logger stays open */
					strcat_s(output, size, "\\opence_bots_campaign.log");
				}

				static void Log(const char* format, ...)
				{
					if(!g_log_path[0])
						return;
					FILE* file = NULL;
					if(fopen_s(&file, g_log_path, "a") != 0 || !file)
						return;
					va_list args;
					va_start(args, format);
					fputs("[DONOR] ", file);
					vfprintf(file, format, args);
					fputc('\n', file);
					va_end(args);
					fflush(file);
					fclose(file);
				}

				void API_FUNC Initialize()
				{
					static bool initialized = false;
					if(initialized)
						return;
					initialized = true;
					if(!g_folder[0])
					{
						FolderPath(g_folder, sizeof(g_folder));
						LogPath(g_log_path, sizeof(g_log_path));
					}
					if(g_folder[0])
					{
						char parent[MAX_PATH];
						strcpy_s(parent, sizeof(parent), g_folder);
						char* slash = strrchr(parent, '\\');
						if(slash)
							*slash = '\0';
						CreateDirectoryA(parent, NULL);                    /* <exe>\bots */
						CreateDirectoryA(g_folder, NULL);                 /* ...\donor_maps (idempotent) */
						Log("folder ready: %s", g_folder);
					}
					g_biped_count = 0;
					g_weapon_count = 0;
				}

				/* Only the requested slice is read: a 476 MB .yelo never goes
				   to RAM in full - just its 0x800 header and its tag block. */
				static bool ReadRange(const char* path, long offset, unsigned long size,
				                      std::vector<unsigned char>& data)
				{
					data.clear();
					HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
					                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
					if(file == INVALID_HANDLE_VALUE)
						return false;
					LARGE_INTEGER file_size;
					if(!GetFileSizeEx(file, &file_size) || file_size.QuadPart <= 0 ||
					   offset < 0 || size == 0 ||
					   static_cast<unsigned long long>(offset) >=
					       static_cast<unsigned long long>(file_size.QuadPart) ||
					   static_cast<unsigned long long>(size) >
					       static_cast<unsigned long long>(file_size.QuadPart) -
					       static_cast<unsigned long long>(offset))
					{
						CloseHandle(file);
						return false;
					}
					LARGE_INTEGER position;
					position.QuadPart = offset;
					if(!SetFilePointerEx(file, position, NULL, FILE_BEGIN))
					{
						CloseHandle(file);
						return false;
					}
					data.resize(static_cast<size_t>(size));
					DWORD read = 0;
					const BOOL ok = ReadFile(file, &data[0], static_cast<DWORD>(size), &read, NULL);
					CloseHandle(file);
					if(!ok || read != size)
					{
						data.clear();
						return false;
					}
					return true;
				}

				static unsigned long U32(const unsigned char* data, unsigned long at)
				{
					return static_cast<unsigned long>(data[at]) |
					       (static_cast<unsigned long>(data[at + 1]) << 8) |
					       (static_cast<unsigned long>(data[at + 2]) << 16) |
					       (static_cast<unsigned long>(data[at + 3]) << 24);
				}

				static unsigned long U32(const std::vector<unsigned char>& data, unsigned long at)
				{
					if(at + 4 > data.size())
						return 0;
					return U32(&data[0], at);
				}

				static unsigned short U16(const unsigned char* data, unsigned long at)
				{
					return static_cast<unsigned short>(data[at]) |
					       (static_cast<unsigned short>(data[at + 1]) << 8);
				}

				static unsigned long SwapGroup(unsigned long value)
				{
					return ((value & 0x000000FFUL) << 24) | ((value & 0x0000FF00UL) << 8) |
					       ((value & 0x00FF0000UL) >> 8) | ((value & 0xFF000000UL) >> 24);
				}

				static bool IsKnownGroupRaw(unsigned long group)
				{
					switch(group)
					{
					case 'bipd': case 'weap': case 'mod2': case 'mode': case 'antr':
					case 'coll': case 'bitm': case 'snd!': case 'effe': case 'jpt!':
					case 'shdr': case 'senv': case 'soso': case 'schi': case 'scex':
					case 'sgla': case 'smet': case 'spla': case 'swat':
					case 'udlg': case 'actv': case 'hlmt':
					case 'actr': case 'item': case 'eqip': case 'vehi': case 'scen':
					case 'lens': case 'pctl': case 'part': case 'cont': case 'ligh':
					case 'foot': case 'phys': case 'hmt ':
						return true;
					default:
						return false;
					}
				}

				/* §129: accept both byte orders ('mod2' and its swap) */
				static bool IsKnownGroup(unsigned long group)
				{
					return IsKnownGroupRaw(group) || IsKnownGroupRaw(SwapGroup(group));
				}

				static unsigned long CanonicalGroup(unsigned long group)
				{
					return IsKnownGroupRaw(group) ? group : SwapGroup(group);
				}

				static bool IsSkippedGroup(unsigned long group)
				{
					/* the plan: scenarios, structures, globals and vehicles are
					   never copied by T2, so they are not traversed either */
					return group == 'scnr' || SwapGroup(group) == 'scnr' ||
					       group == 'sbsp' || SwapGroup(group) == 'sbsp' ||
					       group == 'matg' || SwapGroup(group) == 'matg' ||
					       group == 'vehi' || SwapGroup(group) == 'vehi';
				}

				struct s_instance
				{
					unsigned long group;
					long handle;
					unsigned long name_offset;
					unsigned long data_offset;
				};

				struct s_donor_file
				{
					char path[MAX_PATH];
					std::vector<unsigned char> tag_data;
					std::vector<s_instance> instances;
				};
				static std::vector<s_donor_file> g_files;
				static int g_debug_refs = 0;   /* §128: log first refs of a root */
				static long g_original_tag_count = -1;   /* §139: restore on unload */

				/* §132: a datum handle is unsigned: 0xE1D70063 has bit 31
				   set and the old signed check rejected it */
				static bool ValidHandle(unsigned long handle, unsigned long count)
				{
					if(handle == 0 || handle == 0xFFFFFFFFUL)
						return false;
					const unsigned long index = handle & 0xFFFFUL;
					return index < count;
				}

				static long HandleIndex(long handle)
				{
					return static_cast<long>(static_cast<unsigned short>(handle & 0xFFFF));
				}

				static void ReadName(const std::vector<unsigned char>& data, unsigned long at,
				                     char* output, size_t size)
				{
					output[0] = '\0';
					if(at >= data.size())
						return;
					size_t n = 0;
					while(n + 1 < size && at + n < data.size())
					{
						unsigned char c = data[at + n];
						if(c == 0)
							break;
						output[n] = (c >= 32 && c < 127) ? static_cast<char>(c) : '_';
						n++;
					}
					output[n] = '\0';
				}

				/* walk one root's tag data looking for {group, handle} pairs.
				   T1 is conservative: an unknown schema is simply not followed. */
				static long CountDependencies(const std::vector<unsigned char>& tag_data,
				                              const std::vector<s_instance>& instances,
				                              long root_index,
				                              std::vector<long>& out_deps)
				{
					out_deps.clear();
					std::vector<unsigned char> seen(instances.size(), 0);
					long pending[k_max_walk_tags];
					long pending_count = 0;
					long visited = 0;
					pending[pending_count++] = root_index;
					seen[root_index] = 1;

					while(pending_count > 0 && visited < k_max_walk_tags)
					{
						long current = pending[--pending_count];
						visited++;
						if(IsSkippedGroup(instances[current].group))
							continue;

						unsigned long start = instances[current].data_offset;
						if(start >= tag_data.size())
							continue;
						/* a tag's raw size is not in the instance: stop at the
						   next tag's data offset, or at the end of tag data */
						unsigned long end = tag_data.size();
						for(size_t i = 0; i < instances.size(); i++)
						{
							unsigned long other = instances[i].data_offset;
							if(other > start && other < end)
								end = other;
						}
						if(end - start > 8UL * 1024UL * 1024UL)
							end = start + 8UL * 1024UL * 1024UL;
						/* §128: the neighbouring tag's offset is not a size:
						   bipd is 0x4F4 bytes on disk and weap 0x508, so the
						   fixed struct is always scanned even when the next
						   instance starts closer */
						unsigned long minimum = 0;
						switch(instances[current].group)
						{
						case 'bipd': minimum = 0x4F4; break;
						case 'weap': minimum = 0x508; break;
						case 'hlmt': minimum = 0x200; break;
						case 'actv': minimum = 0x400; break;
						case 'actr': minimum = 0x400; break;
						default: break;
						}
						if(minimum > 0 && start + minimum > end)
							end = (start + minimum <= tag_data.size()) ? start + minimum : static_cast<unsigned long>(tag_data.size());

						for(unsigned long at = start; at + 8 <= end; at += 4)
						{
							unsigned long group = U32(tag_data, at);
							long handle = static_cast<long>(U32(tag_data, at + 4));
							if(!IsKnownGroup(group) || !ValidHandle(handle, instances.size()))
								continue;
							long target = HandleIndex(handle);
							if(target < 0 || static_cast<size_t>(target) >= instances.size() || seen[target])
								continue;
							if(CanonicalGroup(instances[target].group) != CanonicalGroup(group))
								continue;
							if(IsSkippedGroup(group))
								continue;
							seen[target] = 1;
							out_deps.push_back(target);
							if(pending_count < k_max_walk_tags)
								pending[pending_count++] = target;
						}

						/* §125: s_tag_reference as the 16-byte file form
						   { group_tag, name_ptr, name_len, datum_handle }
						   (also try the handle at +8 for other writers) */
						for(unsigned long at = start; at + 16 <= end; at += 4)
						{
							const unsigned long group = U32(tag_data, at);
							const unsigned long name_ptr_d = U32(tag_data, at + 4);
							const unsigned long name_len_d = U32(tag_data, at + 8);
							const unsigned long handle_d = U32(tag_data, at + 12);
							/* §131: report the exact reference and why it is
							   dropped (elite_combat_ultra +0x28 etc.) */
							if(g_debug_refs > 0 &&
							   (CanonicalGroup(group) == 'mod2' || CanonicalGroup(group) == 'antr' ||
							    CanonicalGroup(group) == 'coll' || CanonicalGroup(group) == 'hlmt'))
							{
								const long idx = static_cast<long>(handle_d & 0xFFFF);
								Log("[DONOR] refcheck +0x%03lX group %08X name %08X len %lu handle %08X "
								    "idx %ld count %lu known %d skip %d",
								    at - start, group, name_ptr_d, name_len_d, handle_d, idx,
								    static_cast<unsigned long>(instances.size()),
								    IsKnownGroup(group) ? 1 : 0, IsSkippedGroup(group) ? 1 : 0);
								g_debug_refs--;
							}
							if(!IsKnownGroup(group) || IsSkippedGroup(group))
								continue;
							const unsigned long name_ptr = name_ptr_d;
							const unsigned long name_len = name_len_d;
							/* §127: OS_Tool leaves name_ptr/name_len at 0 in
							   internal sub-references; accept that form too */
							/* §130: name_ptr != 0 with name_len == 0 is valid
							   (elite_combat_ultra: 0x40469FD1/0) */
							const bool name_ok = (name_len <= 512) &&
							    (name_len == 0 ||
							     (name_ptr >= k_tag_data_address &&
							      name_ptr < k_tag_data_address + tag_data.size()));
							if(!name_ok)
								continue;
							unsigned long handle = U32(tag_data, at + 12);
							if((handle >> 16) == 0)
								handle = U32(tag_data, at + 8);
							const unsigned long handle_index = handle & 0xFFFFUL;
							const bool handle_ok = ValidHandle(handle, instances.size()) &&
							    handle_index < instances.size() &&
							    static_cast<unsigned long>(instances[handle_index].handle) == handle;
							if(!handle_ok)
							{
								if(g_debug_refs > 0)
									Log("[DONOR] ref dropped +0x%03lX: handle 0x%08X out of range (idx %lu, inst handle 0x%08X)",
									    at - start, handle, handle_index,
									    handle_index < instances.size() ?
									    static_cast<unsigned long>(instances[handle_index].handle) : 0);
								continue;
							}
							const long target = static_cast<long>(handle_index);
							if(target < 0 || static_cast<size_t>(target) >= instances.size() ||
							   seen[target] ||
							   CanonicalGroup(instances[target].group) != CanonicalGroup(group))
							{
								if(g_debug_refs > 0)
								{
									const unsigned long inst_group =
									    (target >= 0 && static_cast<size_t>(target) < instances.size()) ?
									    instances[target].group : 0;
									Log("[DONOR] ref dropped +0x%03lX: target %ld group %08X != %08X or seen",
									    at - start, target, inst_group, group);
								}
								continue;
							}
							seen[target] = 1;
							out_deps.push_back(target);
							if(g_debug_refs > 0)
							{
								Log("[DONOR]   ref group 0x%08X handle 0x%08X -> inst %ld",
								    group, static_cast<unsigned long>(handle), target);
								g_debug_refs--;
							}
							if(pending_count < k_max_walk_tags)
								pending[pending_count++] = target;
						}
					}
					return visited - 1;
				}

				static void ScanFile(const char* path)
				{
					std::vector<unsigned char> header;
					if(!ReadRange(path, 0, 0x800, header))
					{
						Log("rejected %s: cannot read 0x800 byte header", path);
						return;
					}
					/* CE cache headers come in three shapes we accept:
					   'head' + version 0x261 (OpenSauce in-memory layout),
					   plain 0x07 (stock CE map), or a 'yelo' signature. */
					const unsigned long signature = U32(header, 0);
					const bool has_head = (signature == 'head');
					unsigned long version = has_head ? U32(header, 4) : signature;
					const bool valid_version = has_head ? (version == 0x261) :
					                           (version == 0x07 || signature == 'yelo');
					Log("[DONOR] header %s: signature 0x%08X version 0x%08X yelo@70 0x%08X",
					    path, signature, version, U32(header, 0x70));
					if(!valid_version)
					{
						Log("rejected %s: unknown cache header/version (sig 0x%08X, ver 0x%08X)",
						    path, signature, version);
						return;
					}
					unsigned long tag_data_offset = has_head ? 0x800UL : U32(header, 0x0C);
					unsigned long tag_data_size = has_head ? U32(header, 0x14) : U32(header, 0x10);
					unsigned long index_offset = has_head ? U32(header, 0x10) : U32(header, 0x14);
					unsigned long index_count = has_head ? U32(header, 0x18) : U32(header, 0x18);
					unsigned long instance_base_hint = 0;

					/* SPV3 / Refinery .yelo layout (checked first): the file
					   header carries index_header_offset (0x10) and
					   meta_data_length (0x14); at index_header_offset lives
					   { magic 0x40440000, tag_count, model_data_offset,
					   model_data_size } with model_data_offset + size ==
					   index_header_offset. The whole contiguous
					   [model_data, index + meta) block is the tag data. */
					bool spv3_detected = false;
					{
						/* the pair can be written as (index, meta) or (meta,
						   index) depending on the refinery build: try both */
						const unsigned long pairs[2][2] = {
							{ U32(header, 0x10), U32(header, 0x14) },
							{ U32(header, 0x14), U32(header, 0x10) }
						};
						for(int32 pair = 0; pair < 2 && !spv3_detected; pair++)
						{
							const unsigned long spv3_index = pairs[pair][0];
							const unsigned long spv3_meta = pairs[pair][1];
							if(spv3_index <= 0x800 || spv3_meta < 0x28 ||
							   static_cast<unsigned long long>(spv3_index) + spv3_meta > 0xFFFFFFFFULL)
								continue;
							std::vector<unsigned char> index_header;
							/* s_tag_index (Refinery): +0x00 magic, +0x0C
							   tag_count, +0x14 model_data_offset, +0x20
							   model_data_size, +0x24 'tags' */
							if(!ReadRange(path, static_cast<long>(spv3_index), 0x40, index_header))
								continue;
							const unsigned long magic = U32(index_header, 0x00);
							const unsigned long count = U32(index_header, 0x0C);
							const unsigned long model_offset = U32(index_header, 0x14);
							const unsigned long model_size = U32(index_header, 0x20);
							const unsigned long tags_sig = U32(index_header, 0x24);
							/* +0x00 holds the index_array_pointer
							   (0x40440028 = base + 0x28) in some Refinery
							   builds; the tag data base is still 0x40440000 */
							const unsigned long index_magic =
							    (magic == (k_tag_data_address + 0x28)) ? k_tag_data_address : magic;
							const bool valid = (index_magic == k_tag_data_address) &&
							    tags_sig == 'tags' && count > 0 && count <= k_max_instances &&
							    model_size > 0 &&
							    static_cast<unsigned long long>(model_offset) + model_size == spv3_index;
							if(!valid)
							{
								Log("[DONOR] index header @0x%08X: magic 0x%08X count %lu "
								    "model 0x%08X+0x%08X sig 0x%08X (expected index)",
								    spv3_index, magic, count, model_offset, model_size, tags_sig);
								continue;
							}
							tag_data_offset = model_offset;
							/* §124: the pointer block is model_data + the
							   meta block after the index (52,107,860 bytes
							   for spv3a10), not just index-model */
							tag_data_size = model_size + spv3_meta;
							if(tag_data_size > k_max_tag_data_size)
								tag_data_size = k_max_tag_data_size;
							index_offset = spv3_index;
							index_count = count;
							instance_base_hint = 0x28;   /* after 'tags' */
							spv3_detected = true;
							Log("[DONOR] SPV3 layout: index 0x%08X meta 0x%08X model 0x%08X+0x%08X==index, %lu tags",
							    spv3_index, spv3_meta, tag_data_offset, tag_data_size, index_count);
						}
					}
					if(!spv3_detected &&
					   (tag_data_size == 0 || tag_data_size > k_max_tag_data_size ||
					    index_count == 0 || index_count > k_max_instances))
					{
						/* .yelo files carry (meta, index) in 0x10/0x14 and
						   header[0x0C]=0x800; the SPV3 parser above resolves
						   them, so only genuinely unknown layouts land here */
						if((U32(header, 0x70) == 'yelo' || version == 0x261) &&
						   U32(header, 0x10) > 0x800)
							Log("[DONOR] %s: yelo layout not resolved (meta/index pair)", path);
						else
							Log("rejected %s: bad ranges (data %08X/%08X, index %08X/%08X)",
							    path, tag_data_offset, tag_data_size, index_offset, index_count);
						return;
					}

					bool yelo = (U32(header, 0x70) == 'yelo') || signature == 'yelo';
					std::vector<unsigned char> index;
					if(!ReadRange(path, static_cast<long>(index_offset),
					              (index_count + 8) * 0x20 + 0x40, index))
					{
						Log("rejected %s: cannot read tag index", path);
						return;
					}
					unsigned long instance_base;
					if(instance_base_hint)
						instance_base = instance_base_hint;
					else if(U32(index, 0) == 'tags')
						instance_base = 0x10;
					else if(U32(index, 0x24) == 'tags')
						instance_base = 0x28;
					else
					{
						Log("rejected %s: no 'tags' signature in the tag index", path);
						return;
					}

					std::vector<unsigned char> tag_data;
					if(!ReadRange(path, static_cast<long>(tag_data_offset), tag_data_size, tag_data))
					{
						Log("rejected %s: cannot read tag data", path);
						return;
					}

					long magic = static_cast<long>(k_tag_data_address - tag_data_offset);
					std::vector<s_instance> instances;
					instances.reserve(index_count);
					for(unsigned long i = 0; i < index_count; i++)
					{
						unsigned long at = instance_base + i * 0x20;
						if(at + 0x20 > index.size())
							break;
						s_instance instance;
						instance.group = U32(index, at);
						instance.handle = static_cast<long>(U32(index, at + 0x0C));
						unsigned long name = U32(index, at + 0x10);
						unsigned long base = U32(index, at + 0x14);
						/* SPV3 .yelo: name/data are absolute addresses based
						   on 0x40440000 (not the map magic); translate them
						   first. Stock maps may store file offsets. */
						const bool name_virtual = name >= k_tag_data_address &&
						    static_cast<unsigned long>(name - k_tag_data_address) < tag_data.size();
						const bool base_virtual = base >= k_tag_data_address &&
						    static_cast<unsigned long>(base - k_tag_data_address) < tag_data.size();
						if(spv3_detected)
						{
							/* §123: the pointers may be based on 0x40440000
							   or on the index array pointer (0x40440028), or
							   stored as block offsets. Try every translation
							   relative to the meta block and keep the first
							   that lands inside the loaded block. */
							const long long meta_delta =
							    static_cast<long long>(index_offset) - static_cast<long long>(tag_data_offset);
							const long long block_size = static_cast<long long>(tag_data.size());
							auto translate = [&](unsigned long ptr) -> unsigned long
							{
								const long long candidates[4] = {
									meta_delta + (static_cast<long long>(ptr) - 0x40440000LL),
									meta_delta + (static_cast<long long>(ptr) - 0x40440028LL),
									static_cast<long long>(ptr) - static_cast<long long>(tag_data_offset),
									static_cast<long long>(ptr)
								};
								for(int c = 0; c < 4; c++)
									if(candidates[c] >= 0 && candidates[c] < block_size)
										return static_cast<unsigned long>(candidates[c]);
								return static_cast<unsigned long>(tag_data.size() + 1);
							};
							instance.data_offset = translate(base);
							instance.name_offset = translate(name);
							if(i < 3)
								Log("[DONOR] inst %lu group 0x%08X name 0x%08X->%ld data 0x%08X->%ld",
								    i, instance.group, name, static_cast<long>(instance.name_offset),
								    base, static_cast<long>(instance.data_offset));
						}
						else if(base >= tag_data_offset && base - tag_data_offset < tag_data.size())
							instance.data_offset = base - tag_data_offset;
						else if(base_virtual)
							instance.data_offset = base - k_tag_data_address;
						else
							instance.data_offset = tag_data.size() + 1;
						if(!spv3_detected)
						{
							if(name >= tag_data_offset && name - tag_data_offset < tag_data.size())
								instance.name_offset = name - tag_data_offset;
							else if(name_virtual)
								instance.name_offset = name - k_tag_data_address;
							else
								instance.name_offset = tag_data.size() + 1;
						}
						instances.push_back(instance);
					}

					s_donor_file stored;
					strcpy_s(stored.path, sizeof(stored.path), path);
					stored.tag_data = tag_data;
					stored.instances = instances;
					const long file_index = static_cast<long>(g_files.size());
					g_files.push_back(stored);

					long bipeds = 0;
					long weapons = 0;
					long roots_logged = 0;
					Log("[DONOR] OPEN %s (yelo %d, magic 0x%08X, %ld tags)",
					    path, yelo ? 1 : 0, magic, static_cast<long>(instances.size()));

					for(size_t i = 0; i < instances.size(); i++)
					{
						bool is_biped = instances[i].group == 'bipd';
						bool is_weapon = instances[i].group == 'weap';
						if(!is_biped && !is_weapon)
							continue;
						char name[128];
						ReadName(tag_data, instances[i].name_offset, name, sizeof(name));
						if(is_biped)
							bipeds++;
						else
							weapons++;

						std::vector<long> deps;
						if(strstr(name, "elite_combat_ultra") != nullptr)
							g_debug_refs = 5;
						CountDependencies(tag_data, instances, static_cast<long>(i), deps);
						g_debug_refs = 0;
						s_root root;
						memset(&root, 0, sizeof(root));
						strcpy_s(root.group, sizeof(root.group), is_biped ? "bipd" : "weap");
						strcpy_s(root.path, sizeof(root.path), name);
						root.handle = instances[i].handle;
						root.dependency_count = static_cast<long>(deps.size());
						root.file_index = file_index;
						root.instance_index = static_cast<long>(i);
						g_roots.push_back(root);
						g_root_deps.push_back(deps);

						if(roots_logged < 12)
						{
							Log("root %s '%s' deps %ld", is_biped ? "bipd" : "weap", name,
							    static_cast<long>(deps.size()));
							roots_logged++;
						}
					}

					g_biped_count += bipeds;
					g_weapon_count += weapons;
					Log("found %ld bipds, %ld weaps in %s", bipeds, weapons, path);
					Log("[DONOR] pool available: %ld bipd and %ld weap roots -> ChooseCampaign*",
					    bipeds, weapons);
				}

				/* never touch the main menu / ui.map: the tag table there is
				   not a game and injecting froze the interface (114) */
				static bool DonorContextPlayable()
				{
					auto* globals = Yelo::Cache::CacheFileGlobals();
					if(!globals)
						return false;
					if(!globals->cache_header.name[0])
						return false;
					if(_stricmp(globals->cache_header.name, "ui") == 0)
						return false;
					/* the menu header can also be "levels\ui\ui" */
					if(_strnicmp(globals->cache_header.name, "levels\\ui", 9) == 0)
						return false;
					return true;
				}

				static bool g_preload_mode = false;

				void API_FUNC PreloadDonorCache()
				{
					Initialize();
					g_preload_mode = true;
					Log("[DONOR] preload: reading donor_maps at startup/ui.map");
					ScanOnMapLoad();
					g_preload_mode = false;
				}

				void API_FUNC ScanOnMapLoad()
				{
					Initialize();
					if(!g_preload_mode && !DonorContextPlayable())
					{
						Log("[DONOR] scan skipped: main menu / ui.map");
						return;
					}

					/* §118: detect the active map by checksum+name. A
					   transition ui -> c20 must scan again even if the
					   previous call happened during the menu. */
					static unsigned long last_checksum = 0xFFFFFFFFUL;
					static char last_name[32] = {0};
					auto* globals_now = Yelo::Cache::CacheFileGlobals();
					const unsigned long checksum = globals_now ? globals_now->cache_header.crc : 0;
					const char* current_name = globals_now ? globals_now->cache_header.name : "";
					const bool map_changed = checksum != last_checksum ||
					    _stricmp(current_name, last_name) != 0;
					/* §121: only consider the map scanned after g_files has
					   actually been populated; a ui.map skip must never
					   poison the next playable map. */
					if(!g_files.empty())
					{
						/* §122: the startup preload already has the donors;
						   reuse them instead of reading the .yelo again */
						last_checksum = checksum;
						strcpy_s(last_name, sizeof(last_name), current_name);
						Log("[DONOR] scan skipped: using preloaded %d donor file(s) for '%s'",
						    static_cast<int>(g_files.size()), current_name);
						return;
					}
					Log("[DONOR] map changed -> '%s' (checksum 0x%08X), scanning", current_name, checksum);
					if(!g_folder[0])
						return;
					char pattern[MAX_PATH];
					strcpy_s(pattern, sizeof(pattern), g_folder);
					strcat_s(pattern, sizeof(pattern), "\\*.*");
					WIN32_FIND_DATAA find_data;
					Log("[DONOR] scan dir: %s (pattern %s)", g_folder, pattern);
					HANDLE find = FindFirstFileA(pattern, &find_data);
					if(find == INVALID_HANDLE_VALUE)
					{
						Log("[DONOR] FindFirstFileA(%s) failed, GetLastError %lu",
						    pattern, static_cast<unsigned long>(GetLastError()));
						if(_stricmp(g_folder, "C:\\HALOCE\\bots\\donor_maps") != 0)
						{
							strcpy_s(g_folder, sizeof(g_folder), "C:\\HALOCE\\bots\\donor_maps");
							ScanOnMapLoad();   /* fallback: fixed install folder */
						}
						else
							Log("[DONOR] scan dir found 0 files: %s", g_folder);
						return;
					}
					g_biped_count = 0;
					g_weapon_count = 0;
					g_files.clear();
					g_roots.clear();
					g_root_deps.clear();
					g_injected_bipeds.clear();
					g_injected_weapons.clear();
					g_injected_tag_bytes = 0;
					long files = 0;
					do
					{
						if(find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
							continue;
						char* dot = strrchr(find_data.cFileName, '.');
						if(!dot)
							continue;
						/* §135: prebuilt OpenCE tag packs are detected (rpak
						   v2 header); their tags are relocated by OpenCE's
						   format, not by our .yelo walker */
						if(_stricmp(dot, ".tagpack") == 0)
						{
							char pack_path[MAX_PATH];
							strcpy_s(pack_path, sizeof(pack_path), g_folder);
							strcat_s(pack_path, sizeof(pack_path), "\\");
							strcat_s(pack_path, sizeof(pack_path), find_data.cFileName);
							std::vector<unsigned char> pack_header;
							if(ReadRange(pack_path, 0, 16, pack_header))
								Log("[DONOR] tagpack %s: magic 0x%08X format %lu maps %lu (prebuilt, not expanded by this build)",
								    find_data.cFileName, U32(pack_header, 0), U32(pack_header, 4), U32(pack_header, 12));
							continue;
						}
						/* only OpenSauce .yelo packs: resource maps such as
						   loc.map/sounds.map/bitmaps.map are not donors */
						if(_stricmp(dot, ".yelo") != 0)
						{
							Log("[DONOR] candidate skipped (not .yelo): %s", find_data.cFileName);
							continue;
						}
						Log("[DONOR] candidate .yelo: %s", find_data.cFileName);
						if(files >= 2)
						{
							Log("scan limit: only the first 2 .yelo donors are read");
							break;
						}
						const unsigned long long file_size =
							(static_cast<unsigned long long>(find_data.nFileSizeHigh) << 32) |
							find_data.nFileSizeLow;
						if(file_size > (1ULL << 30))
						{
							Log("donor skipped (too large, %llu bytes): %s",
								file_size, find_data.cFileName);
							continue;
						}
						char path[MAX_PATH];
						strcpy_s(path, sizeof(path), g_folder);
						strcat_s(path, sizeof(path), "\\");
						strcat_s(path, sizeof(path), find_data.cFileName);
						files++;
						try { ScanFile(path); }
						catch(const std::bad_alloc&)
						{
							Log("[DONOR] %s: std::bad_alloc while cloning, file skipped", path);
						}
						catch(...)
						{
							Log("[DONOR] %s: unexpected exception while cloning, file skipped", path);
						}
					} while(FindNextFileA(find, &find_data));
					FindClose(find);
					Log("scan complete: %ld donor file(s), %ld bipds, %ld weaps",
					    files, g_biped_count, g_weapon_count);
					/* §121: mark the map only after real donor files were
					   read; an empty scan retries on the next call */
					if(g_files.size() > 0)
					{
						last_checksum = checksum;
						strcpy_s(last_name, sizeof(last_name), current_name);
					}
					else
						Log("[DONOR] scan complete but no .yelo loaded; will retry");
				}

				/* destination tag lookup by group + name (the plan's rule: a
				   tag the level already has wins and is reused) */
				static long FindDestination(const unsigned long group, const char* name)
				{
					auto* index = Yelo::TagGroups::Index();
					auto* instances = Yelo::TagGroups::Instances();
					if(!index || !instances)
						return -1;
					for(long i = 0; i < index->count; i++)
					{
						if(instances[i].group_tag != group || !instances[i].name)
							continue;
						if(_stricmp(instances[i].name, name) == 0)
							return i;
					}
					return -1;
				}

				static bool IsInjectableBiped(const unsigned long group, const char* name)
				{
					if(group != 'bipd' || !name)
						return false;
					const bool excluded = strstr(name, "flood") || strstr(name, "grunt") ||
					                      strstr(name, "jackal") || strstr(name, "hunter") ||
					                      strstr(name, "sentinel") || strstr(name, "monitor") ||
					                      strstr(name, "pilot") || strstr(name, "dead");
					if(excluded)
						return false;
					/* §127: only playable allied bipeds reach the campaign
					   pool (SPV3 names them cmt\characters\...) */
					return strstr(name, "spartan") || strstr(name, "cyborg") ||
					       strstr(name, "marine") || strstr(name, "odst") ||
					       strstr(name, "elite");
				}

				struct s_name_entry
				{
					unsigned long group;
					char name[128];
				};

				static unsigned long TagSize(const s_donor_file& file, unsigned long instance)
				{
					unsigned long start = file.instances[instance].data_offset;
					if(start >= file.tag_data.size())
						return 0;
					unsigned long end = static_cast<unsigned long>(file.tag_data.size());
					for(size_t i = 0; i < file.instances.size(); i++)
					{
						unsigned long other = file.instances[i].data_offset;
						if(other > start && other < end)
							end = other;
					}
					unsigned long size = end - start;
					if(size > 1024UL * 1024UL)   /* never copy a pathological tag */
						size = 1024UL * 1024UL;
					return size;
				}

				/* ------------------------------------------------------------------ */
				/* T3: raw resources kept outside the donor tag data                   */
				/* (bitmaps.map / sounds.map) go to a VirtualAlloc pool and the        */
				/* tag's external flag is cleared.                                     */
				/* ------------------------------------------------------------------ */

				static void* g_external_pool = nullptr;
				static unsigned long g_external_pool_size = 0;
				static unsigned long g_external_pool_used = 0;

				/* §116: never load bitmaps.map (2 GB) or sounds.map into
				   RAM: keep the 64-bit handles and read only the requested
				   ranges into the 32 MB pool. */
				static HANDLE g_bitmaps_file = INVALID_HANDLE_VALUE;
				static HANDLE g_sounds_file = INVALID_HANDLE_VALUE;
				static char g_external_source[MAX_PATH] = {0};

				/* opens the 64-bit resource map once; its size is only read
				   and logged, never allocated */
				static HANDLE OpenResourceMap(const char* path, const char* label)
				{
					HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
					                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
					if(file == INVALID_HANDLE_VALUE)
					{
						Log("[DONOR] external %s: %s (missing, error %lu)", label, path,
						    static_cast<unsigned long>(GetLastError()));
						return INVALID_HANDLE_VALUE;
					}
					LARGE_INTEGER size;
					if(!GetFileSizeEx(file, &size) || size.QuadPart <= 0)
					{
						Log("[DONOR] external %s: %s (GetFileSizeEx error %lu)", label, path,
						    static_cast<unsigned long>(GetLastError()));
						CloseHandle(file);
						return INVALID_HANDLE_VALUE;
					}
					Log("[DONOR] external %s: %s (ok, %llu bytes)", label, path,
					    static_cast<unsigned long long>(size.QuadPart));
					return file;
				}

				/* copies [offset, offset+size) of an open resource map into a
				   pre-allocated pool block (64-bit pointers, Win32-safe) */
				static bool ExternalRead(HANDLE file, long offset, unsigned long size,
				                         unsigned char* destination)
				{
					if(file == INVALID_HANDLE_VALUE || !destination || size == 0)
						return false;
					LARGE_INTEGER position;
					position.QuadPart = offset;
					if(!SetFilePointerEx(file, position, NULL, FILE_BEGIN))
						return false;
					DWORD read = 0;
					return ReadFile(file, destination, size, &read, NULL) && read == size;
				}

				static void ResolveMapPath(const char* donor_path, const char* file,
					char* out, size_t out_size)
				{
					out[0] = 0;
					strcpy_s(out, out_size, donor_path);
					char* slash = strrchr(out, '\\');
					if(slash)
					{
						slash[1] = 0;
						strcat_s(out, out_size, file);
						if(GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
							return;
					}
					_snprintf_s(out, out_size, _TRUNCATE,
						"C:\\Users\\CrMar\\Documents\\My Games\\Halo SPV3\\maps\\%s", file);
					if(GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
						return;
					_snprintf_s(out, out_size, _TRUNCATE,
						"C:\\HALOCE\\bots\\donor_maps\\%s", file);
					if(GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
						return;
					_snprintf_s(out, out_size, _TRUNCATE, "C:\\HALOCE\\maps\\%s", file);
				}

				static void LoadExternalResources(const char* donor_path)
				{
					if(g_external_source[0] &&
						_stricmp(g_external_source, donor_path) == 0)
						return;

					strcpy_s(g_external_source, sizeof(g_external_source), donor_path);
					if(g_bitmaps_file != INVALID_HANDLE_VALUE)
						CloseHandle(g_bitmaps_file);
					if(g_sounds_file != INVALID_HANDLE_VALUE)
						CloseHandle(g_sounds_file);
					g_bitmaps_file = INVALID_HANDLE_VALUE;
					g_sounds_file = INVALID_HANDLE_VALUE;

					char path[MAX_PATH];
					ResolveMapPath(donor_path, "bitmaps.map", path, sizeof(path));
					g_bitmaps_file = OpenResourceMap(path, "bitmaps.map");

					ResolveMapPath(donor_path, "sounds.map", path, sizeof(path));
					g_sounds_file = OpenResourceMap(path, "sounds.map");
				}

				static unsigned char* PoolAlloc(unsigned long size)
				{
					if(size == 0 || size > 32UL * 1024UL * 1024UL)
						return nullptr;

					if(!g_external_pool)
					{
						/* §116: on-demand ranges only, 32 MB hard cap */
						g_external_pool_size = 32UL * 1024UL * 1024UL;
						g_external_pool = VirtualAlloc(nullptr, g_external_pool_size,
							MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
						g_external_pool_used = 0;
						Log("[DONOR] external pool base %p size %lu (donor tag refs -> this pool)",
						    g_external_pool, g_external_pool_size);
						if(!g_external_pool)
						{
							Log("[DONOR] external pool allocation failed");
							return nullptr;
						}
					}
					if(g_external_pool_used + size > g_external_pool_size)
					{
						Log("[DONOR] external pool full (%lu + %lu of %lu)",
							g_external_pool_used, size, g_external_pool_size);
						return nullptr;
					}

					unsigned char* result = reinterpret_cast<unsigned char*>(g_external_pool) +
						g_external_pool_used;
					g_external_pool_used += (size + 15) & ~15UL;
					return result;
				}

				void API_FUNC DisposeExternalPool()
				{
					/* §139: the engine's tag dispose (0x44388C) walks
					   tag_index->count; hide the injected slots before the
					   map (and the pool) goes away. */
					auto* tag_index = Yelo::TagGroups::Index();
					if(tag_index && g_original_tag_count >= 0 &&
					   static_cast<long>(tag_index->count) > g_original_tag_count)
					{
						Log("[DONOR] restoring tag_index->count %lu -> %ld before unload",
						    static_cast<unsigned long>(tag_index->count), g_original_tag_count);
						tag_index->count = g_original_tag_count;
					}
					g_original_tag_count = -1;

					if(g_external_pool)
					{
						VirtualFree(g_external_pool, 0, MEM_RELEASE);
						g_external_pool = nullptr;
					}
					g_external_pool_used = 0;
					g_external_source[0] = 0;
					/* §123: donor staging buffers live until map unload */
					for(size_t f = 0; f < g_files.size(); f++)
						std::vector<unsigned char>().swap(g_files[f].tag_data);
					g_files.clear();
					g_roots.clear();
					g_root_deps.clear();
					g_injected_bipeds.clear();
					g_injected_weapons.clear();
					if(g_bitmaps_file != INVALID_HANDLE_VALUE)
						CloseHandle(g_bitmaps_file);
					if(g_sounds_file != INVALID_HANDLE_VALUE)
						CloseHandle(g_sounds_file);
					g_bitmaps_file = INVALID_HANDLE_VALUE;
					g_sounds_file = INVALID_HANDLE_VALUE;
				}

				static unsigned long BitmapBytes(int16 width, int16 height, int16 depth,
					int16 format, int16 mipmaps)
				{
					if(width <= 0 || height <= 0 || depth <= 0)
						return 0;
					unsigned long bpp = 32;	/* a8r8g8b8/x8r8g8b8 */
					switch(format)
					{
					case 2: case 3: case 4: bpp = 16; break;	/* r5g6b5/a1r5g5b5/a4r4g4b4 */
					case 5: case 6: bpp = 8; break;			/* a8/y8 */
					case 7: case 8: bpp = 16; break;			/* ay8/a8y8 */
					case 9: bpp = 4; break;					/* dxt1 */
					case 10: case 11: bpp = 8; break;			/* dxt3/dxt5 */
					default: bpp = 8; break;					/* p8/p8a8 */
					}
					unsigned long w = static_cast<unsigned long>(width);
					unsigned long h = static_cast<unsigned long>(height);
					unsigned long d = static_cast<unsigned long>(depth);
					unsigned long total = 0;
					const int mips = mipmaps > 0 ? mipmaps : 1;
					for(int mip = 0; mip < mips && w > 0 && h > 0; mip++)
					{
						total += (w * h * d * bpp) / 8;
						w >>= 1;
						h >>= 1;
					}
					return total;
				}

				static void FixBitmapExternal(unsigned char* destination, unsigned long size)
				{
					for(unsigned long at = 0; at + 0x30 <= size; at += 4)
					{
						if(U32(destination, at) != 0x6D746962)	/* 'bitm' */
							continue;

						const unsigned short flags = static_cast<unsigned short>(
							U16(destination, at + 0x0E));
						if((flags & 0x0100) == 0)	/* in_data_file */
							continue;

						const long pixels_offset = static_cast<long>(U32(destination, at + 0x18));
						const unsigned long bytes = BitmapBytes(
							static_cast<int16>(U16(destination, at + 0x04)),
							static_cast<int16>(U16(destination, at + 0x06)),
							static_cast<int16>(U16(destination, at + 0x08)),
							static_cast<int16>(U16(destination, at + 0x0C)),
							static_cast<int16>(U16(destination, at + 0x14)));

						if(bytes == 0 || pixels_offset < 0)
							continue;

						unsigned char* copy = PoolAlloc(bytes);
						if(!copy)
							continue;
						if(!ExternalRead(g_bitmaps_file, pixels_offset, bytes, copy))
						{
							Log("[DONOR] bitmap external read failed at %ld (%lu bytes)",
							    pixels_offset, bytes);
							continue;
						}
						*reinterpret_cast<unsigned long*>(destination + at + 0x2C) =
							reinterpret_cast<unsigned long>(copy);
						destination[at + 0x0E] = static_cast<unsigned char>(flags & ~0x0100);
						destination[at + 0x0F] = static_cast<unsigned char>((flags & ~0x0100) >> 8);
						Log("[DONOR] bitmap external data %lu bytes at %ld -> pool %p",
							bytes, pixels_offset, copy);
					}
				}

				static void FixSoundExternal(unsigned char* destination, unsigned long size)
				{
					if(size < 0x9C)
						return;

					const unsigned long ranges_count = U32(destination, 0x90);
					const unsigned long ranges_address = U32(destination, 0x94);
					if(ranges_count == 0 || ranges_count > 256 ||
						ranges_address < reinterpret_cast<unsigned long>(destination) ||
						ranges_address + ranges_count * 0x48 >
							reinterpret_cast<unsigned long>(destination) + size)
						return;

					for(unsigned long r = 0; r < ranges_count; r++)
					{
						unsigned char* range = reinterpret_cast<unsigned char*>(
							ranges_address + r * 0x48);
						const unsigned long perms_count = U32(range, 0x3C);
						const unsigned long perms_address = U32(range, 0x40);
						if(perms_count == 0 || perms_count > 256 ||
							perms_address < reinterpret_cast<unsigned long>(destination) ||
							perms_address + perms_count * 0x7C >
								reinterpret_cast<unsigned long>(destination) + size)
							continue;

						for(unsigned long p = 0; p < perms_count; p++)
						{
							unsigned char* perm = reinterpret_cast<unsigned char*>(
								perms_address + p * 0x7C);
							const unsigned long sample_size = U32(perm, 0x40);
							const unsigned long sample_flags = U32(perm, 0x44);
							const long sample_offset = static_cast<long>(U32(perm, 0x48));
							if((sample_flags & 1) == 0)	/* in sounds data file */
								continue;
							if(sample_size == 0 || sample_size > 4UL * 1024UL * 1024UL ||
								sample_offset < 0)
								continue;

							unsigned char* copy = PoolAlloc(sample_size);
							if(!copy)
								continue;
							if(!ExternalRead(g_sounds_file, sample_offset, sample_size, copy))
								continue;
							*reinterpret_cast<unsigned long*>(perm + 0x4C) =
								reinterpret_cast<unsigned long>(copy);
							*reinterpret_cast<unsigned long*>(perm + 0x44) = sample_flags & ~1UL;
							Log("[DONOR] sound external data %lu bytes at %ld -> pool %p",
								sample_size, sample_offset, copy);
						}
					}
				}

				static void FixExternalResources(unsigned char* destination, unsigned long size,
					unsigned long group, const char* donor_path)
				{
					LoadExternalResources(donor_path);
					if(group == 'bitm')
						FixBitmapExternal(destination, size);
					else if(group == 'snd!')
						FixSoundExternal(destination, size);
				}

				/* §137: relocate every t_tag_block {count, address, def} of a
				   cloned tag, at every nesting level. The block arrays were
				   copied inside the tag, so a fixed-point scan of the tag
				   bytes reaches depth 8 without guessing element sizes. */
				static void RelocateTagBlocksRecursive(unsigned char* tag, unsigned long size,
				                                       const unsigned char* donor, unsigned long donor_size)
				{
					if(!tag || !donor || size < 12 || donor_size == 0)
						return;
					const unsigned long tag_base = reinterpret_cast<unsigned long>(tag);
					const unsigned long donor_base = reinterpret_cast<unsigned long>(donor);
					const unsigned long long delta =
					    static_cast<unsigned long long>(tag_base) -
					    static_cast<unsigned long long>(donor_base);
					for(int pass = 0; pass < 8; pass++)
					{
						bool changed = false;
						for(unsigned long at = 0; at + 12 <= size; at += 4)
						{
							const unsigned long count = U32(tag, at);
							const unsigned long address = U32(tag, at + 4);
							if(count == 0 || count > 0x10000UL)
								continue;
							unsigned long new_address = address;
							if(address >= donor_base && address - donor_base < donor_size)
							{
								new_address = static_cast<unsigned long>(
								    static_cast<unsigned long long>(address) + delta);
								changed = true;
							}
							else if(address >= tag_base && address < tag_base + size)
							{
								/* already inside the cloned tag */
							}
							else
								continue;
							tag[at + 4] = static_cast<unsigned char>(new_address & 0xFF);
							tag[at + 5] = static_cast<unsigned char>((new_address >> 8) & 0xFF);
							tag[at + 6] = static_cast<unsigned char>((new_address >> 16) & 0xFF);
							tag[at + 7] = static_cast<unsigned char>((new_address >> 24) & 0xFF);
						}
						if(!changed)
							break;
					}
				}

				/* §136: walk geometries(+0xD0)->parts(+0x24) and zero the
				   vertex/strip counts+offsets so the engine's model
				   post-processor never follows donor model_data offsets. */
				static void NeutralizeMod2(unsigned char* tag, unsigned long size)
				{
					if(size < 0xE0)
						return;
					const unsigned long base = reinterpret_cast<unsigned long>(tag);
					auto inrange = [&](unsigned long p, unsigned long n) -> bool
					{
						return p >= base && p + n >= p && p + n <= base + size;
					};
					const unsigned long geo_count = U32(tag, 0xD0);
					const unsigned long geo_addr = U32(tag, 0xD4);
					if(geo_count == 0 || geo_count > 256 || !inrange(geo_addr, geo_count * 0x30))
						return;
					for(unsigned long g = 0; g < geo_count; g++)
					{
						unsigned char* geom = reinterpret_cast<unsigned char*>(geo_addr + g * 0x30);
						const unsigned long part_count = U32(geom, 0x24);
						const unsigned long part_addr = U32(geom, 0x28);
						if(part_count == 0 || part_count > 32 ||
						   !inrange(part_addr, part_count * 0x84))
							continue;
						for(unsigned long p = 0; p < part_count; p++)
						{
							unsigned char* part = reinterpret_cast<unsigned char*>(part_addr + p * 0x84);
							memset(part + 0x48, 0, 4);   /* strip triangle count */
							memset(part + 0x4C, 0, 4);   /* strip offset */
							memset(part + 0x58, 0, 4);   /* vertex count */
							memset(part + 0x64, 0, 4);   /* vertex offset */
						}
					}
				}

				void API_FUNC InjectOnMapLoad()
				{
					/* §141: runtime .yelo injection is disabled by default.
					   A donor weapon/biped whose mod2 was neutralized still
					   crashes on equip (0x004FC56D); the campaign now uses
					   the map's own (or .yelo's native) tags, which Choose*
					   already enumerates with tag_iterator. */
					Log("[DONOR] runtime .yelo injection disabled (using map/yelo native tags)");
					return;

					/* §120: after skipping ui.map the folder was never
					   scanned and g_files stayed empty; scan it here before
					   injecting so the map change does populate the roots */
					if(g_files.empty() && DonorContextPlayable())
					{
						Log("[DONOR] inject: donor files empty, scanning folder first");
						ScanOnMapLoad();
					}
					if(g_roots.empty())
					{
						Log("[DONOR] inject skipped: no donor roots (scan found nothing)");
						return;
					}
					if(!DonorContextPlayable())
					{
						Log("[DONOR] inject skipped: main menu / ui.map");
						return;
					}

					auto* globals = Yelo::Cache::CacheFileGlobals();
					auto* index = Yelo::TagGroups::Index();
					if(!globals || !index || !Yelo::TagGroups::Instances())
					{
						Log("inject skipped: no live tag globals");
						return;
					}

					if(g_original_tag_count < 0)
						g_original_tag_count = static_cast<long>(index->count);
					const unsigned long capacity = Yelo::Enums::k_tag_allocation_size_upgrade;
					const unsigned long used = globals->cache_header.tag_memory_size;
					if(used >= capacity)
					{
						Log("budget exceeded: tag heap already full (%lu of %lu)", used, capacity);
						return;
					}
					unsigned long remaining = capacity - used;
					if(remaining > 16UL * 1024UL * 1024UL)
						remaining = 16UL * 1024UL * 1024UL;

					/* OpenSauce's external-data loader already used some of the
					   free heap; leave it room and validate every write. */
					unsigned char* cursor = reinterpret_cast<unsigned char*>(index) + used +
					                        4UL * 1024UL * 1024UL;
					if(IsBadWritePtr(cursor, remaining))
					{
						Log("budget exceeded: free tag heap is not writable");
						return;
					}

					std::vector< std::vector<long> > dest_map(g_files.size());
					for(size_t f = 0; f < g_files.size(); f++)
						dest_map[f].assign(g_files[f].instances.size(), -1);

					long injected_bipeds = 0;
					long injected_weapons = 0;
					long injected_tags = 0;
					unsigned long bytes_used = 0;

					/* §133: at most 6 distinct bipeds (2 spartan/cyborg,
					   2 marine/odst, 2 elite) and 6 functional weapons; a
					   full SPV3 dump is >15,000 sub-tags and overflows the
					   engine's tag table. */
					std::vector<size_t> selected;
					int pick_spartan = 0, pick_marine = 0, pick_elite = 0, pick_weapon = 0;
					std::vector<const char*> picked_names;
					for(size_t r = 0; r < g_roots.size(); r++)
					{
						const s_root& root = g_roots[r];
						if(root.dependency_count < 2)
							continue;
						bool duplicate = false;
						for(size_t n = 0; n < picked_names.size(); n++)
							if(_stricmp(picked_names[n], root.path) == 0)
							{
								duplicate = true;
								break;
							}
						if(duplicate)
							continue;
						if(strcmp(root.group, "bipd") == 0)
						{
							/* §138: injecting a biped whose mod2 cannot be
							   rebuilt crashes object_new (0x4FBDB9) whether
							   the model is NONE or neutralized. Until the
							   model buffers are reconstructed, bipeds stay
							   native; only functional weapons are injected. */
							Log("[DONOR] bipd root '%s' skipped: mod2 rebuild pending", root.path);
							continue;
						}
						else if(strcmp(root.group, "weap") == 0)
						{
							if(pick_weapon >= 2)
								continue;
							pick_weapon++;
						}
						else
							continue;
						selected.push_back(r);
						picked_names.push_back(root.path);
					}
					Log("[DONOR] inject selection: %d roots (spartan %d, marine %d, elite %d, weapon %d)",
					    static_cast<int>(selected.size()), pick_spartan, pick_marine, pick_elite, pick_weapon);
					/* §140 audit: tag_bundle.c replaces part vertex/strip
					   offsets with offsets inside the bundle's own file-data
					   arena, which OpenCE owns at load. CE 1.10's model_data
					   arena is engine-owned and not appendable from a DLL;
					   a real 3D loader needs the engine model loader hooked
					   (0x00504CBE sits inside a 0x14-byte-stride accessor). */
					Log("[DONOR] mod2: engine model_data arena is not appendable here; bipeds stay native");

					for(size_t si = 0; si < selected.size(); si++)
					{
						const size_t r = selected[si];
						const s_root& root = g_roots[r];
						Log("[DONOR] inject root '%s' group %s deps %ld file %ld inst %ld",
						    root.path, root.group, root.dependency_count, root.file_index, root.instance_index);
						/* §126: an incomplete biped/weapon (no children cloned)
						   must never reach ChooseCampaign*: its inner handles
						   still point at unrelated c20 tags and crash object_new */
						if(root.dependency_count < 2)
						{
							Log("[DONOR] inject root skipped: incomplete (deps %ld < 2)",
							    root.dependency_count);
							continue;
						}
						if(root.file_index < 0 || root.file_index >= static_cast<long>(g_files.size()))
						{
							Log("[DONOR] inject root skipped: file index %ld out of range", root.file_index);
							continue;
						}
						s_donor_file& file = g_files[static_cast<size_t>(root.file_index)];

						std::vector<long> wanted;
						wanted.push_back(root.instance_index);
						if(root.instance_index < static_cast<long>(g_root_deps[r].size()) ||
						   static_cast<size_t>(root.instance_index) < file.instances.size())
						{
							for(size_t d = 0; d < g_root_deps[r].size(); d++)
								wanted.push_back(g_root_deps[r][d]);
						}

						/* dedup against the destination and within the root */
						std::vector<long> todo;
						std::vector<s_name_entry> names;
						unsigned long need = 0;
						for(size_t w = 0; w < wanted.size(); w++)
						{
							long donor_index = wanted[w];
							if(donor_index < 0 || static_cast<size_t>(donor_index) >= file.instances.size())
								continue;
							s_instance& donor = file.instances[static_cast<size_t>(donor_index)];
							if(IsSkippedGroup(donor.group))
								continue;
							/* §136: mod2 is cloned; its geometry parts are
							   neutralized after the copy (the donor offsets
							   point into SPV3's model_data, not c20's) */
							char name[128];
							ReadName(file.tag_data, donor.name_offset, name, sizeof(name));
							bool duplicate = false;
							for(size_t n = 0; n < names.size(); n++)
							{
								if(names[n].group == donor.group &&
								   _stricmp(names[n].name, name) == 0)
								{
									duplicate = true;
									break;
								}
							}
							if(duplicate)
								continue;
							long existing = FindDestination(donor.group, name);
							if(existing >= 0)
							{
								dest_map[static_cast<size_t>(root.file_index)][static_cast<size_t>(donor_index)] = existing;
								continue;
							}
							unsigned long size = TagSize(file, static_cast<unsigned long>(donor_index));
							if(size == 0)
								continue;
							need += size + 0x100;                     /* tag data + its name */
							todo.push_back(donor_index);
							s_name_entry entry;
							entry.group = donor.group;
							strcpy_s(entry.name, sizeof(entry.name), name);
							names.push_back(entry);
						}
						if(need == 0)
						{
							Log("[DONOR] inject root skipped: no copyable tags (deps %ld, file %ld)",
							    root.dependency_count, root.file_index);
							continue;
						}
						if(need > remaining - bytes_used)
						{
							Log("budget exceeded: root '%s' needs %lu bytes, %lu left",
							    root.path, need, remaining - bytes_used);
							continue;
						}

						/* assign destination indices first, so tag refs can be
						   rewritten while the bytes are copied */
						/* §133: keep a 512-slot safety margin below the
						   engine's expanded tag table */
						if(static_cast<unsigned long>(index->count) + todo.size() + 512UL >
						   Yelo::Enums::k_maximum_simultaneous_tag_instances_upgrade)
						{
							Log("[DONOR] tag table margin reached (%ld used + %d needed), stopping",
							    static_cast<long>(index->count), static_cast<int>(todo.size()));
							return;
						}
						for(size_t w = 0; w < todo.size(); w++)
						{
							long donor_index = todo[w];
							long dest_index = index->count;
							if(dest_index >= Yelo::Enums::k_maximum_simultaneous_tag_instances_upgrade)
							{
								Log("budget exceeded: tag instance table is full");
								return;
							}
							dest_map[static_cast<size_t>(root.file_index)][static_cast<size_t>(donor_index)] = dest_index;
							index->count++;
						}

						auto* instances = const_cast<Yelo::Cache::s_cache_tag_instance*>(
						    Yelo::TagGroups::Instances());
						for(size_t w = 0; w < todo.size(); w++)
						{
							long donor_index = todo[w];
							s_instance& donor = file.instances[static_cast<size_t>(donor_index)];
							long dest_index = dest_map[static_cast<size_t>(root.file_index)][static_cast<size_t>(donor_index)];
							unsigned long size = TagSize(file, static_cast<unsigned long>(donor_index));
							unsigned char* destination = cursor;
							if(IsBadWritePtr(destination, size + 0x100))
								break;
							memcpy(destination, &file.tag_data[0] + donor.data_offset, size);
							cursor += size;

							char name[128];
							ReadName(file.tag_data, donor.name_offset, name, sizeof(name));
							char* name_copy = reinterpret_cast<char*>(cursor);
							strcpy_s(name_copy, 0x100, name);
							cursor += 0x100;

							/* reflexives and tag references: {count, pointer}
							   and {group, handle} pairs, relocated to the new
							   heap/indices. External raw data stays null (T3
							   only handles data contained in the donor file). */
							long fixups = 0;
							for(unsigned long at = 0; at + 8 <= size; at += 4)
							{
								unsigned long first = U32(destination, at);
								unsigned long second = U32(destination, at + 4);
								if(IsKnownGroup(first) && ValidHandle(second, file.instances.size()))
								{
									long donor_target = HandleIndex(static_cast<long>(second));
									long dest_target = -1;
									std::vector<long>& mapping = dest_map[static_cast<size_t>(root.file_index)];
									if(donor_target >= 0 &&
									   static_cast<size_t>(donor_target) < mapping.size() &&
									   static_cast<size_t>(donor_target) < file.instances.size() &&
									   mapping[static_cast<size_t>(donor_target)] >= 0 &&
									   CanonicalGroup(file.instances[static_cast<size_t>(donor_target)].group) ==
									   CanonicalGroup(first))
										dest_target = mapping[static_cast<size_t>(donor_target)];
									if(dest_target >= 0)
									{
										short salt = static_cast<short>(second >> 16);
										unsigned long handle = static_cast<unsigned long>(
										    static_cast<unsigned short>(salt)) << 16 |
										    static_cast<unsigned short>(dest_target);
										destination[at + 4] = static_cast<unsigned char>(handle & 0xFF);
										destination[at + 5] = static_cast<unsigned char>((handle >> 8) & 0xFF);
										destination[at + 6] = static_cast<unsigned char>((handle >> 16) & 0xFF);
										destination[at + 7] = static_cast<unsigned char>((handle >> 24) & 0xFF);
										fixups++;
									}
									else if(CanonicalGroup(first) == 'mod2' || CanonicalGroup(first) == 'mode')
									{
										/* §134: the model tag was not cloned */
										destination[at + 4] = destination[at + 5] = 0;
										destination[at + 6] = destination[at + 7] = 0;
									}
								}
								else if(first > 0 && first <= 0xFFFF &&
								        second >= donor.data_offset &&
								        second - donor.data_offset < file.tag_data.size())
								{
									unsigned long long delta = reinterpret_cast<unsigned long long>(destination) -
									                           reinterpret_cast<unsigned long long>(&file.tag_data[0] + donor.data_offset);
									unsigned long long relocated = static_cast<unsigned long long>(second) + delta;
									unsigned long value = static_cast<unsigned long>(relocated & 0xFFFFFFFFUL);
									destination[at + 4] = static_cast<unsigned char>(value & 0xFF);
									destination[at + 5] = static_cast<unsigned char>((value >> 8) & 0xFF);
									destination[at + 6] = static_cast<unsigned char>((value >> 16) & 0xFF);
									destination[at + 7] = static_cast<unsigned char>((value >> 24) & 0xFF);
									fixups++;
								}
							}

							(void)fixups;

							/* T3: bitmaps/sounds live in external .map files */
							FixExternalResources(destination, size, donor.group, file.path);

							/* §126: rewrite the handle of every 16-byte
							   s_tag_reference {group, name_ptr, name_len,
							   handle} to the cloned child's new handle. Old
							   handles left in hlmt/mod2/coll/antr/phys were
							   why object_new crashed on a SPV3 biped. */
							for(unsigned long at = 0; at + 16 <= size; at += 4)
							{
								const unsigned long group = U32(destination, at);
								if(!IsKnownGroup(group) || IsSkippedGroup(group))
									continue;
								const unsigned long name_ptr = U32(destination, at + 4);
								const unsigned long name_len = U32(destination, at + 8);
								long handle = static_cast<long>(U32(destination, at + 12));
								if((static_cast<unsigned long>(handle) >> 16) == 0 ||
								   !ValidHandle(handle, file.instances.size()))
									continue;
								/* §130: with name_len 0 the pointer is not
								   validated (SPV3 keeps 0x4046xxxx there) */
								if(name_len > 512 ||
								   (name_len != 0 && name_ptr < k_tag_data_address))
									continue;
								const long donor_target = HandleIndex(handle);
								std::vector<long>& mapping = dest_map[static_cast<size_t>(root.file_index)];
								if(donor_target < 0 || static_cast<size_t>(donor_target) >= mapping.size())
									continue;
								const long dest_target = mapping[static_cast<size_t>(donor_target)];
								if(dest_target < 0 ||
								   CanonicalGroup(file.instances[static_cast<size_t>(donor_target)].group) !=
								   CanonicalGroup(group))
								{
									/* §134: reference to a model tag that was
									   deliberately not cloned -> NONE */
									if(CanonicalGroup(group) == 'mod2' || CanonicalGroup(group) == 'mode')
										destination[at + 12] = destination[at + 13] =
										    destination[at + 14] = destination[at + 15] = 0;
									continue;
								}
								const unsigned long new_handle =
								    (static_cast<unsigned long>(static_cast<unsigned short>(handle >> 16)) << 16) |
								    static_cast<unsigned short>(dest_target);
								destination[at + 12] = static_cast<unsigned char>(new_handle & 0xFF);
								destination[at + 13] = static_cast<unsigned char>((new_handle >> 8) & 0xFF);
								destination[at + 14] = static_cast<unsigned char>((new_handle >> 16) & 0xFF);
								destination[at + 15] = static_cast<unsigned char>((new_handle >> 24) & 0xFF);
								fixups++;
							}

							RelocateTagBlocksRecursive(destination, size,
							    &file.tag_data[0] + donor.data_offset, size);

							if(CanonicalGroup(donor.group) == 'mod2')
								NeutralizeMod2(destination, size);

							Yelo::Cache::s_cache_tag_instance& instance = instances[dest_index];
							memset(&instance, 0, sizeof(instance));
							instance.group_tag = donor.group;
							instance.handle = Yelo::datum_index::Create(
							    static_cast<short>(dest_index),
							    static_cast<short>(donor.handle >> 16)).handle;
							instance.name = name_copy;
							instance.base_address = destination;
							bytes_used += size + 0x100;
							injected_tags++;

							if(IsInjectableBiped(donor.group, name_copy))
								g_injected_bipeds.push_back(instance.handle.handle);
							else if(donor.group == 'weap')
								g_injected_weapons.push_back(instance.handle.handle);

							(void)fixups;
						}
					}

					injected_bipeds = static_cast<long>(g_injected_bipeds.size());
					injected_weapons = static_cast<long>(g_injected_weapons.size());
					Log("injected %ld bipds, %ld weaps (total %ld tags, %lu KB)",
					    injected_bipeds, injected_weapons, injected_tags, bytes_used / 1024UL);
					for(size_t i = 0; i < g_injected_bipeds.size() && i < 15; i++)
					{
						const char* path = "";
						for(size_t r = 0; r < g_roots.size(); r++)
							if(g_roots[r].handle == g_injected_bipeds[i])
							{
								path = g_roots[r].path;
								break;
							}
						Log("[DONOR] registered bipd '%s' handle 0x%08X -> ChooseCampaignBiped",
						    path, static_cast<unsigned long>(g_injected_bipeds[i]));
					}
					for(size_t i = 0; i < g_injected_weapons.size() && i < 15; i++)
					{
						const char* path = "";
						for(size_t r = 0; r < g_roots.size(); r++)
							if(g_roots[r].handle == g_injected_weapons[i])
							{
								path = g_roots[r].path;
								break;
							}
						Log("[DONOR] registered weap '%s' handle 0x%08X -> ChooseCampaignWeapon",
						    path, static_cast<unsigned long>(g_injected_weapons[i]));
					}
					g_injected_tag_bytes = static_cast<long>(bytes_used);

					/* §123: keep the preloaded g_files/g_roots alive: a second
					   InjectOnMapLoad (map change / EnsureCampaignBots) must
					   find the buffers instead of reporting 0 tags. They are
					   released in DisposeExternalPool on map unload. */
				}

				long API_FUNC BipedCount()
				{
					return g_biped_count;
				}

				long API_FUNC WeaponCount()
				{
					return g_weapon_count;
				}

				long API_FUNC RootCount()
				{
					return static_cast<long>(g_roots.size());
				}

				const s_root* API_FUNC Root(long index)
				{
					if(index < 0 || static_cast<size_t>(index) >= g_roots.size())
						return NULL;
					return &g_roots[static_cast<size_t>(index)];
				}

				long API_FUNC DependencyCount(long root)
				{
					if(root < 0 || static_cast<size_t>(root) >= g_root_deps.size())
						return 0;
					return static_cast<long>(g_root_deps[static_cast<size_t>(root)].size());
				}

				long API_FUNC Dependency(long root, long index)
				{
					if(root < 0 || static_cast<size_t>(root) >= g_root_deps.size() ||
					   index < 0 || static_cast<size_t>(index) >= g_root_deps[static_cast<size_t>(root)].size())
						return -1;
					return g_root_deps[static_cast<size_t>(root)][static_cast<size_t>(index)];
				}

				long API_FUNC InjectedBipedCount()
				{
					return static_cast<long>(g_injected_bipeds.size());
				}

				long API_FUNC InjectedWeaponCount()
				{
					return static_cast<long>(g_injected_weapons.size());
				}

				long API_FUNC InjectedBiped(long index)
				{
					if(index < 0 || static_cast<size_t>(index) >= g_injected_bipeds.size())
						return -1;
					return g_injected_bipeds[static_cast<size_t>(index)];
				}

				long API_FUNC InjectedWeapon(long index)
				{
					if(index < 0 || static_cast<size_t>(index) >= g_injected_weapons.size())
						return -1;
					return g_injected_weapons[static_cast<size_t>(index)];
				}
			};
		};
	};
};
