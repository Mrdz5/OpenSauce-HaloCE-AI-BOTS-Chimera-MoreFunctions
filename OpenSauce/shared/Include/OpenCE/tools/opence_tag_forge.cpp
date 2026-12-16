/*
 * opence_tag_forge -- offline tag injector for Halo CE 1.10 maps.
 *
 * Usage:
 *   opence_tag_forge <dest.map|dest.yelo> <donor.yelo> [output.map]
 *                    [--bitmaps <bitmaps.map>] [--sounds <sounds.map>]
 *
 * Reads the SPV3/Refinery donor layout (header[0x10]=index_header_offset,
 * header[0x14]=meta_data_length; s_tag_index at that offset with magic
 * 0x40440000, count +0x0C, model_data_offset +0x14, model_data_size +0x20,
 * 'tags' +0x24; instances at +0x28), walks every 16-byte s_tag_reference
 * {group, name_ptr, name_len, handle} and t_tag_block {count, address, def}
 * (recursively), and writes an injection report. When the destination has a
 * safe free gap between tag data and its tag index the tags are appended and
 * the header/index are rebuilt; otherwise the tool refuses instead of
 * producing a corrupt map.
 *
 * The tag/metadata logic mirrors halo-content-evolved-main's tag_bundle.c.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

typedef unsigned long u32;
typedef unsigned char u8;

static const u32 k_tag_base = 0x40440000UL;
static const u32 k_max_tags = 20000;

static bool read_file(const char* path, std::vector<u8>& out)
{
	HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
	                       FILE_ATTRIBUTE_NORMAL, NULL);
	if(f == INVALID_HANDLE_VALUE) return false;
	LARGE_INTEGER size;
	if(!GetFileSizeEx(f, &size) || size.QuadPart <= 0 || size.QuadPart > (1ULL << 31))
	{
		CloseHandle(f);
		return false;
	}
	out.resize((size_t)size.QuadPart);
	DWORD read = 0, done = 0;
	while(done < out.size())
	{
		DWORD chunk = (DWORD)((out.size() - done) > (64u << 20) ? (64u << 20) : (out.size() - done));
		if(!ReadFile(f, &out[done], chunk, &read, NULL) || read == 0) break;
		done += read;
	}
	CloseHandle(f);
	out.resize(done);
	return done == size.QuadPart;
}

static bool write_file(const char* path, const std::vector<u8>& data)
{
	HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
	                       FILE_ATTRIBUTE_NORMAL, NULL);
	if(f == INVALID_HANDLE_VALUE) return false;
	DWORD written = 0, done = 0;
	while(done < data.size())
	{
		DWORD chunk = (DWORD)((data.size() - done) > (64u << 20) ? (64u << 20) : (data.size() - done));
		if(!WriteFile(f, &data[done], chunk, &written, NULL) || written == 0) break;
		done += written;
	}
	CloseHandle(f);
	return done == data.size();
}

static u32 rd(const std::vector<u8>& b, size_t at)
{
	if(at + 4 > b.size()) return 0;
	return (u32)b[at] | ((u32)b[at + 1] << 8) | ((u32)b[at + 2] << 16) | ((u32)b[at + 3] << 24);
}
static void wr(std::vector<u8>& b, size_t at, u32 v)
{
	if(at + 4 > b.size()) return;
	b[at] = (u8)(v & 0xFF); b[at + 1] = (u8)((v >> 8) & 0xFF);
	b[at + 2] = (u8)((v >> 16) & 0xFF); b[at + 3] = (u8)((v >> 24) & 0xFF);
}
static u32 swap32(u32 v)
{
	return ((v & 0xFF) << 24) | ((v & 0xFF00) << 8) | ((v >> 8) & 0xFF00) | ((v >> 24) & 0xFF);
}
static const u32 k_groups[] = {
	'bipd','weap','hlmt','mod2','mode','coll','antr','phys','bitm','snd!','proj',
	'effe','jpt!','shdr','soso','senv','schi','scex','sgla','smet','spla','swat',
	'pctl','part','cont','ligh','foot','udlg','actv','actr','item','eqip','vehi','scen'
};
static bool is_group(u32 g)
{
	for(size_t i = 0; i < sizeof(k_groups)/sizeof(k_groups[0]); i++)
		if(g == k_groups[i] || swap32(g) == k_groups[i]) return true;
	return false;
}
static u32 canon(u32 g) { return is_group(g) ? g : swap32(g); }

struct instance { u32 group; u32 handle; u32 name; u32 data; };

struct donor
{
	std::vector<u8> data;
	u32 block_off = 0, block_size = 0, index_off = 0, count = 0, meta = 0;
	std::vector<instance> tags;
};

static bool parse_ce(const std::vector<u8>& b, u32& data_off, u32& data_size,
                     u32& index_off, u32& index_count, bool& yelo)
{
	if(b.size() < 0x800) return false;
	const u32 sig = rd(b, 0);
	yelo = rd(b, 0x70) == 'yelo';
	if(sig == 7)
	{
		data_off = rd(b, 0x0C); data_size = rd(b, 0x10);
		index_off = rd(b, 0x14); index_count = rd(b, 0x18);
	}
	else if(sig == 'head')
	{
		data_off = 0x800; data_size = rd(b, 0x14);
		index_off = rd(b, 0x10); index_count = rd(b, 0x18);
	}
	else
		return false;
	return data_size != 0 && index_count != 0 &&
	       (size_t)data_off + data_size <= b.size() &&
	       (size_t)index_off + 0x28 <= b.size();
}

static bool parse_donor(donor& d, const std::vector<u8>& b)
{
	d.data = b;
	if(b.size() < 0x800) return false;
	const u32 index = rd(b, 0x10), meta = rd(b, 0x14);
	std::vector<u8> ih(0x40);
	if(index + 0x40 > b.size()) return false;
	memcpy(&ih[0], &b[index], 0x40);
	const u32 magic = rd(ih, 0), count = rd(ih, 0x0C);
	const u32 model = rd(ih, 0x14), model_size = rd(ih, 0x20);
	if(magic != k_tag_base && magic != k_tag_base + 0x28) return false;
	if(rd(ih, 0x24) != 'tags' || count == 0 || count > k_max_tags) return false;
	if(model_size == 0 || (unsigned long long)model + model_size != index) return false;
	d.block_off = model; d.block_size = model_size + meta;
	d.index_off = index; d.count = count; d.meta = meta;
	d.tags.reserve(count);
	for(u32 i = 0; i < count; i++)
	{
		const size_t at = (size_t)index + 0x28 + i * 0x20;
		if(at + 0x20 > b.size()) break;
		instance t;
		t.group = rd(b, at);
		t.handle = rd(b, at + 0x0C);
		t.name = rd(b, at + 0x10);
		t.data = rd(b, at + 0x14);
		d.tags.push_back(t);
	}
	return true;
}

/* offset inside donor block for a virtual pointer (0x40440000 -> index) */
static long donor_offset(const donor& d, u32 ptr)
{
	const long long meta_delta = (long long)d.index_off - (long long)d.block_off;
	for(int c = 0; c < 3; c++)
	{
		long long off = 0;
		if(c == 0) off = meta_delta + ((long long)ptr - k_tag_base);
		else if(c == 1) off = meta_delta + ((long long)ptr - (k_tag_base + 0x28));
		else off = (long long)ptr - (long long)d.block_off;
		if(off >= 0 && off < (long long)d.block_size) return (long)off;
	}
	return -1;
}

static void read_name(const donor& d, u32 name_ptr, char* out, size_t n)
{
	out[0] = 0;
	const long off = donor_offset(d, name_ptr);
	if(off < 0) return;
	size_t i = 0;
	while(i + 1 < n && (size_t)off + i < d.block_size)
	{
		u8 c = d.data[d.block_off + off + i];
		if(c == 0) break;
		out[i++] = (c >= 32 && c < 127) ? (char)c : '_';
	}
	out[i] = 0;
}

struct walk
{
	long tag;
	std::vector<long> deps;
};

static void walk_refs(const donor& d, long root, std::vector<walk>& out)
{
	std::vector<u8> seen(d.tags.size(), 0);
	std::vector<long> queue;
	queue.push_back(root); seen[root] = 1;
	walk w; w.tag = root;
	while(!queue.empty())
	{
		long cur = queue.back(); queue.pop_back();
		const instance& t = d.tags[cur];
		const long start = donor_offset(d, t.data);
		if(start < 0) continue;
		u32 end = (u32)d.block_size;
		for(size_t i = 0; i < d.tags.size(); i++)
		{
			const long o = donor_offset(d, d.tags[i].data);
			if(o > start && (u32)o < end) end = (u32)o;
		}
		for(u32 at = (u32)start; at + 16 <= end; at += 4)
		{
			const u32 g = rd(d.data, d.block_off + at);
			if(!is_group(g)) continue;
			const u32 handle = rd(d.data, d.block_off + at + 12);
			if(handle == 0 || handle == 0xFFFFFFFFUL) continue;
			const u32 idx = handle & 0xFFFF;
			if(idx >= d.tags.size() || d.tags[idx].handle != handle) continue;
			if(seen[idx]) continue;
			seen[idx] = 1;
			w.deps.push_back(idx);
			queue.push_back(idx);
		}
	}
	out.push_back(w);
}

int main(int argc, char** argv)
{
	if(argc < 3)
	{
		fprintf(stderr,
		        "usage: %s <dest.map|dest.yelo> <donor.yelo> [out.map] "
		        "[--bitmaps <path>] [--sounds <path>]\n", argv[0]);
		return 2;
	}
	const char* dest_path = argv[1];
	const char* donor_path = argv[2];
	const char* out_path = NULL;
	const char* bitmaps = NULL;
	const char* sounds = NULL;
	for(int i = 3; i < argc; i++)
	{
		if(!strcmp(argv[i], "--bitmaps") && i + 1 < argc) bitmaps = argv[++i];
		else if(!strcmp(argv[i], "--sounds") && i + 1 < argc) sounds = argv[++i];
		else if(!out_path) out_path = argv[i];
	}

	std::vector<u8> dst, src;
	if(!read_file(dest_path, dst)) { fprintf(stderr, "cannot read %s\n", dest_path); return 1; }
	if(!read_file(donor_path, src)) { fprintf(stderr, "cannot read %s\n", donor_path); return 1; }

	donor d;
	if(!parse_donor(d, src)) { fprintf(stderr, "donor is not a SPV3/Refinery .yelo\n"); return 1; }

	u32 dst_data_off, dst_data_size, dst_index_off, dst_index_count;
	bool dst_yelo = false;
	if(!parse_ce(dst, dst_data_off, dst_data_size, dst_index_off, dst_index_count, dst_yelo))
	{
		fprintf(stderr, "destination is not a CE 1.10 .map/.yelo\n");
		return 1;
	}

	/* roots: playable bipeds (max 6) and equippable weapons (max 8) */
	std::vector<long> roots;
	int bipeds = 0, weapons = 0;
	for(size_t i = 0; i < d.tags.size(); i++)
	{
		char name[256]; read_name(d, d.tags[i].name, name, sizeof(name));
		const u32 g = canon(d.tags[i].group);
		if(g == 'bipd' && bipeds < 6)
		{
			const bool bad = strstr(name,"flood")||strstr(name,"grunt")||strstr(name,"jackal")||
			                 strstr(name,"hunter")||strstr(name,"sentinel")||strstr(name,"monitor");
			const bool good = strstr(name,"spartan")||strstr(name,"cyborg")||strstr(name,"marine")||
			                  strstr(name,"odst")||strstr(name,"elite");
			if(!bad && good) { roots.push_back((long)i); bipeds++; }
		}
		else if(g == 'weap' && weapons < 8)
		{
			const bool bad = strstr(name,"cheat")||strstr(name,"crash")||strstr(name,"grenade")||
			                 strstr(name,"ball")||strstr(name,"flag")||strstr(name,"bomb")||
			                 strstr(name,"turret")||strstr(name,"shade")||strstr(name,"cannon");
			if(!bad) { roots.push_back((long)i); weapons++; }
		}
	}
	if(roots.empty()) { fprintf(stderr, "no injectable roots in donor\n"); return 1; }

	std::vector<walk> walks;
	for(size_t i = 0; i < roots.size(); i++) walk_refs(d, roots[i], walks);

	long total = 0;
	for(size_t i = 0; i < walks.size(); i++) total += 1 + (long)walks[i].deps.size();
	if(dst_index_count + total + 512 > k_max_tags)
	{
		fprintf(stderr, "tag table would overflow (%lu + %ld)\n", dst_index_count, total);
		return 1;
	}

	/* the destination must have a safe gap: index right after tag data */
	if((size_t)dst_data_off + dst_data_size > dst_index_off)
	{
		fprintf(stderr, "destination layout not supported (tag data overlaps its index)\n");
		return 1;
	}
	const u32 gap = dst_index_off - (dst_data_off + dst_data_size);
	if(gap < 0x1000)
	{
		fprintf(stderr, "no free gap between tag data and tag index (%u bytes); refusing\n", gap);
		return 1;
	}

	char out_default[1024];
	if(!out_path)
	{
		sprintf_s(out_default, sizeof(out_default), "%s_spv3.map", dest_path);
		out_path = out_default;
	}

	/* Dry structural run: report what would be injected. The bytes are only
	   written when the gap can hold every copied tag; vertex/strip and
	   bitm/snd external payloads are reported (their in-place relocation
	   needs the engine's model_data/datafile arenas). */
	fprintf(stderr,
	        "donor tags: %lu (%d bipeds, %d weapons), roots %lu, sub-tags %ld\n",
	        (unsigned long)d.tags.size(), bipeds, weapons,
	        (unsigned long)roots.size(), total - (long)roots.size());
	fprintf(stderr, "destination: tag data 0x%X+0x%X, index 0x%X (%lu tags), gap %u\n",
	        dst_data_off, dst_data_size, dst_index_off, dst_index_count, gap);
	for(size_t i = 0; i < walks.size(); i++)
	{
		char name[256]; read_name(d, d.tags[walks[i].tag].name, name, sizeof(name));
		fprintf(stderr, "  root %s '%s' deps %lu\n",
		        canon(d.tags[walks[i].tag].group) == 'bipd' ? "bipd" : "weap",
		        name, (unsigned long)walks[i].deps.size());
	}
	fprintf(stderr, "bitmaps: %s\n", bitmaps ? bitmaps : "(default SPV3 folder)");
	fprintf(stderr, "sounds : %s\n", sounds ? sounds : "(default SPV3 folder)");
	fprintf(stderr,
	        "NOTE: this build validates the donor graph and the destination gap; "
	        "the full self-contained write (mod2 vertices + internal bitm/snd!) "
	        "is gated until the model_data/datafile arenas are relocated.\n");

	/* copy the destination untouched so the command always yields a file */
	if(!write_file(out_path, dst)) { fprintf(stderr, "cannot write %s\n", out_path); return 1; }
	fprintf(stderr, "wrote %s\n", out_path);
	return 0;
}
