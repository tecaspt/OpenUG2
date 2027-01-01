#include "crash_camera.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>

static int point_ok(const float p[3]) {
    return p && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]);
}

int crash_camera_eye(const RoadSegment *road, float along, int side, float eye[3]) {
    if (!road || !eye || (side != -1 && side != 1) || !isfinite(along) ||
        !isfinite(road->length) || along < 0 || along > road->length ||
        (road->dir_x == 0 && road->dir_y == 0)) return 0;
    float width = side < 0 ? road->left_width : road->right_width;
    if (!isfinite(width) || width < 0) return 0;
    float lateral = side * (width - 2.0f);
    float p[3] = {
        road->x + along * road->dir_x + lateral * road->dir_y,
        road->y + along * road->dir_y - lateral * road->dir_x,
        road->z + (along * road->slope_longitudinal + lateral * road->slope_lateral) / 128.0f + 1.0f
    };
    if (!point_ok(p)) return 0;
    memcpy(eye, p, sizeof p);
    return 1;
}

static const RoadSector *camera_sector(const GpsRetailNetwork *n, unsigned id) {
    const RoadSector *found = NULL;
    for (size_t i = 0; i < n->roads.sector_count; i++) {
        const RoadSector *s = &n->roads.sectors[i];
        if (s->id != id) continue;
        if (found || s->first_segment > n->roads.segment_count ||
            s->segment_count > n->roads.segment_count - s->first_segment) return NULL;
        found = s;
    }
    return found;
}

static int camera_oriented(const GpsRetailNetwork *n, GpsRetailStep step,
                           RoadSegment *road, const RoadSector **sector) {
    const RoadSector *s = camera_sector(n, step.sector);
    if (!s || step.direction > 1 || step.segment >= s->segment_count) return 0;
    const RoadSegment *r = &n->roads.segments[s->first_segment + step.segment];
    *road = *r;
    if (!step.direction) {
        const RoadSegment *previous = step.segment ? r - 1 : r;
        if (r->slope_lateral == INT8_MIN || previous->slope_longitudinal == INT8_MIN) return 0;
        road->left_width = r->right_width;
        road->right_width = r->left_width;
        road->slope_lateral = (int8_t)-r->slope_lateral;
        road->slope_longitudinal = (int8_t)-previous->slope_longitudinal;
        road->dir_x = -previous->dir_x;
        road->dir_y = -previous->dir_y;
    }
    if (!isfinite(road->x) || !isfinite(road->y) || !isfinite(road->z) ||
        !isfinite(road->dir_x) || !isfinite(road->dir_y) ||
        (road->dir_x == 0 && road->dir_y == 0) ||
        !isfinite(road->left_width) || road->left_width < 0 ||
        !isfinite(road->right_width) || road->right_width < 0) return 0;
    *sector = s;
    return 1;
}

static double camera_wrap(double value, double loop) {
    if (loop > 0) {
        if (value > loop * 0.5) value -= loop;
        else if (value < -loop * 0.5) value += loop;
    }
    return value;
}

static int camera_point_valid(const RoadSegment *r) {
    return isfinite(r->x) && isfinite(r->y) && isfinite(r->z) &&
           isfinite(r->dir_x) && isfinite(r->dir_y) && (r->dir_x != 0 || r->dir_y != 0) &&
           isfinite(r->left_width) && r->left_width >= 0 &&
           isfinite(r->right_width) && r->right_width >= 0 &&
           isfinite(r->length) && r->length >= 0;
}

/* Both searches visit the same subset of a sector. A distant origin
 * can skip points even if the origin itself is inactive. The winner
 * alone goes on to the width and length tests. */
static int camera_nominate(const GpsRetailNetwork *n, const RoadSector *sector,
                           const CrashRoadMotion *m, double *limit, size_t *index) {
    int found = 0;
    for (size_t i = 0; i < sector->segment_count;) {
        const RoadSegment *r = &n->roads.segments[sector->first_segment+i];
        if (!camera_point_valid(r) || !isfinite(r->race_distance)) return 0;
        double dx = (double)m->player[0]-r->x;
        double dy = (double)m->player[1]-r->y;
        double dz = (double)m->player[2]-r->z;
        double delta = camera_wrap((double)r->race_distance-m->race_distance, m->loop_length);
        double score = fmax(hypot(hypot(dx,dy),dz), fabs(delta)-50);
        if ((r->flags & (1u<<27)) && score < *limit) {
            *limit = score;
            *index = i;
            found = 1;
        }
        /* Bound the floating-point value before converting it to an
         * index, including on malformed inputs with extreme coordinates. */
        double steps = score * 0.02;
        if (steps >= (double)(sector->segment_count-i)+1) break;
        i += steps >= 3 ? (size_t)steps-1 : 1;
    }
    return found;
}

static int camera_local(const GpsRetailNetwork *n, const RoadSector *chosen,
                        int direction, const CrashRoadMotion *m, GpsRetailStep *out) {
    size_t index = 0;
    double best = 50;
    if (chosen->segment_count > UINT16_MAX ||
        !camera_nominate(n,chosen,m,&best,&index)) return 0;
    GpsRetailStep target = {chosen->id,(uint16_t)index,direction};
    RoadSegment oriented;
    const RoadSector *ignored;
    if (!camera_oriented(n,target,&oriented,&ignored)) return 0;
    const RoadSegment *actual = &n->roads.segments[chosen->first_segment+index];
    const RoadSegment *previous = index ? actual-1 : actual;
    if (!isfinite(previous->length) || previous->length < 0 || !isfinite(actual->length) || actual->length < 0)
        return 0;
    double x = (double)m->player[0]-oriented.x, y = (double)m->player[1]-oriented.y;
    double lateral = x*oriented.dir_y-y*oriented.dir_x;
    double along = x*oriented.dir_x+y*oriented.dir_y;
    double low = direction ? -previous->length : -actual->length;
    double high = direction ? actual->length : previous->length;
    if (lateral < -(double)oriented.left_width-5 || lateral > (double)oriented.right_width+5 ||
        along < low-5 || along > high+5) return 0;
    *out = target;
    return 1;
}

static int camera_motion_ok(const CrashRoadMotion *m) {
    return m && point_ok(m->player) && point_ok(m->velocity) && isfinite(m->forward_mps) &&
           isfinite(m->race_distance) && isfinite(m->loop_length) && m->loop_length >= 0 &&
           (m->reverse == 0 || m->reverse == 1);
}

int crash_camera_signpost(const GpsRetailNetwork *n, GpsRetailStep current,
                          const CrashRoadMotion *m, GpsRetailStep *out) {
    if (!n || !out || !n->roads.sectors || !n->roads.segments ||
        (n->connection_count && !n->connections) || current.direction > 1 ||
        !camera_motion_ok(m) || m->forward_mps <= 1) return CRASH_ROAD_KEEP;
    const RoadSector *cur = camera_sector(n, current.sector);
    if (!cur || current.segment >= cur->segment_count) return CRASH_ROAD_KEEP;
    /* A sign offers two directions. Neither point may have been passed.
     * Normalising the car velocity scales every candidate equally. */
    const RoadSector *chosen = NULL;
    double best = 0;
    for (size_t i = 0; i < n->connection_count; i++) {
        const GpsRetailConnection *c = &n->connections[i];
        if (!isfinite(c->race_distance)) continue;
        double d = camera_wrap((double)m->race_distance - c->race_distance, m->loop_length);
        if (m->reverse) d = -d;
        if (!(d > 0 && d < 300)) continue;
        const RoadSector *s[2];
        const RoadSegment *r[2];
        int valid = 1;
        for (int j = 0; j < 2; j++) {
            if (c->choice_sector[j] < 0 || c->choice_index[j] < 0 ||
                !(s[j] = camera_sector(n, (unsigned)c->choice_sector[j])) ||
                (size_t)c->choice_index[j] >= s[j]->segment_count) { valid = 0; break; }
            r[j] = &n->roads.segments[s[j]->first_segment + (size_t)c->choice_index[j]];
            if (!camera_point_valid(r[j]) ||
                ((double)m->player[0]-r[j]->x)*r[j]->dir_x +
                ((double)m->player[1]-r[j]->y)*r[j]->dir_y >= 0) { valid = 0; break; }
        }
        if (!valid) continue;
        for (int j = 0; j < 2; j++) {
            double dot = (double)m->velocity[0]*r[j]->dir_x + (double)m->velocity[1]*r[j]->dir_y;
            if (dot > best) { best = dot; chosen = s[j]; }
        }
    }
    if (!chosen || chosen->id == current.sector) return CRASH_ROAD_KEEP;
    /* The first gate uses a forward origin, even on an inactive road. */
    const RoadSegment *nearest = NULL;
    double nearest_d = 99999;
    for (size_t i = 0; i < chosen->segment_count; i++) {
        const RoadSegment *r = &n->roads.segments[chosen->first_segment+i];
        if (!camera_point_valid(r)) continue;
        double x = (double)m->player[0]-r->x, y = (double)m->player[1]-r->y, z = (double)m->player[2]-r->z;
        if (x*r->dir_x + y*r->dir_y >= -0.1) continue;
        double distance = hypot(hypot(x,y),z);
        if (distance < nearest_d) { nearest_d = distance; nearest = r; }
    }
    if (!nearest) return CRASH_ROAD_KEEP;
    double x = (double)m->player[0]-nearest->x, y = (double)m->player[1]-nearest->y;
    double lateral = x*nearest->dir_y-y*nearest->dir_x;
    if (!(lateral > -nearest->left_width && lateral < nearest->right_width) ||
        fabs((double)m->player[2]-nearest->z) > 5) return CRASH_ROAD_KEEP;

    return camera_local(n,chosen,current.direction,m,out) ?
           CRASH_ROAD_CHANGE : CRASH_ROAD_RELOCATE;
}

int crash_camera_direction(const GpsRetailNetwork *n, GpsRetailStep current,
                           const CrashRoadMotion *m, float speed_mps,
                           const float forward[2]) {
    if (!n || !n->roads.sectors || !n->roads.segments || !m || !point_ok(m->velocity) ||
        !forward || !isfinite(forward[0]) || !isfinite(forward[1]) ||
        !isfinite(speed_mps) || speed_mps < 0) return -1;
    RoadSegment road;
    const RoadSector *sector;
    if (!camera_oriented(n,current,&road,&sector)) return -1;
    double x = forward[0], y = forward[1];
    if ((double)speed_mps * 2.237f > 10) {
        double length = hypot(m->velocity[0],m->velocity[1]);
        x = length ? m->velocity[0]/length : 1;
        y = length ? m->velocity[1]/length : 0;
    }
    return x*road.dir_x + y*road.dir_y < -0.707f ? !current.direction : current.direction;
}

/* A sector can be identified unambiguously only once. The ID is 16 bits
 * in the event file. Check the directory in one pass, independent of order. */
static int camera_directory_valid(const RoadSectors *roads) {
    if (roads->sector_count > (size_t)UINT16_MAX+1) return 0;
    unsigned char seen[UINT16_MAX/8+1] = {0};
    for (size_t i = 0; i < roads->sector_count; i++) {
        const RoadSector *s = &roads->sectors[i];
        if (s->first_segment > roads->segment_count || s->segment_count > UINT16_MAX ||
            s->segment_count > roads->segment_count-s->first_segment) return 0;
        unsigned bit = 1u << (s->id % 8);
        if (seen[s->id/8] & bit) return 0;
        seen[s->id/8] |= bit;
    }
    return 1;
}

static int camera_inside_road(const RoadSegment *r, size_t index, const float player[3]) {
    const RoadSegment *prev = index ? r-1 : r;
    if (!isfinite(prev->length) || prev->length < 0) return 0;
    double x = (double)player[0]-r->x, y = (double)player[1]-r->y;
    double lateral = x*r->dir_y - y*r->dir_x;
    double along = x*r->dir_x + y*r->dir_y;
    return fabs((double)player[2]-r->z) < 4 &&
           lateral > -r->left_width && lateral < r->right_width &&
           along > -prev->length && along < r->length;
}

int crash_camera_locate(const GpsRetailNetwork *n, int hint, int direction,
                        const CrashRoadMotion *m, GpsRetailStep *out) {
    if (!n || !n->roads.sectors || !n->roads.segments || !m || !out ||
        hint < -1 || hint > UINT16_MAX || (direction != 0 && direction != 1) ||
        !point_ok(m->player) || !isfinite(m->race_distance) ||
        !isfinite(m->loop_length) || m->loop_length < 0 ||
        !camera_directory_valid(&n->roads)) return 0;
    if (hint >= 0) {
        const RoadSector *s = camera_sector(n,(unsigned)hint);
        if (s && camera_local(n,s,direction,m,out)) return 1;
    }
    for (int strict = 1; strict >= 0; strict--) {
        double best = strict ? 100.0 : 999999.0;
        const RoadSector *winner = NULL;
        size_t selected = 0;
        for (size_t i = 0; i < n->roads.sector_count; i++) {
            const RoadSector *s = &n->roads.sectors[i];
            if (s->type || !(s->flags & 0x40) || (strict && !s->has_lanes) ||
                !isfinite(s->min_x) || !isfinite(s->min_y) ||
                !isfinite(s->max_x) || !isfinite(s->max_y) ||
                s->min_x > s->max_x || s->min_y > s->max_y ||
                m->player[0] < s->min_x-best || m->player[0] > s->max_x+best ||
                m->player[1] < s->min_y-best || m->player[1] > s->max_y+best) continue;
            /* The live registry is in ascending ID order. Keep the same
             * tie result even if the file puts a lower ID later. */
            size_t index = 0;
            double local = strict ? 100.0 : 999999.0;
            if (!camera_nominate(n,s,m,&local,&index) || local > best ||
                (winner && local == best && s->id > winner->id)) continue;
            const RoadSegment *r = &n->roads.segments[s->first_segment+index];
            if (strict && !camera_inside_road(r,index,m->player)) continue;
            best = local;
            winner = s;
            selected = index;
        }
        if (winner) {
            *out = (GpsRetailStep){winner->id,(uint16_t)selected,(unsigned char)direction};
            return 1;
        }
    }
    return 0;
}

/* Returns 0 at an end or invalid link, 1 for a sequential step and 2 for a link. */
static int camera_next(const GpsRetailNetwork *n, GpsRetailStep at,
                       const RoadSector *sector, GpsRetailStep *next, uint32_t *flags) {
    const RoadSegment *r = &n->roads.segments[sector->first_segment + at.segment];
    for (int j = 0; j < 2; j++) {
        unsigned ref = r->connection[j];
        if (ref == UINT16_MAX || ref >= n->connection_count) continue;
        const GpsRetailConnection *c = &n->connections[ref];
        uint32_t f = c->raw_flags;
        unsigned type = f & 15u;
        if (((f >> 18) & 1u) == at.direction) continue;
        if (type == 3) return 0;
        /* A classified forward branch is available in this direction.
         * Marked optional corners also need the recent-turn guard. */
        int forward_branch = type == 0 && !(f & (1u << 26));
        if (!forward_branch && type != 2 && type != 8) continue;
        if (c->sector[0] < 0 || c->index[0] < 0) return 0;
        const RoadSector *dest = camera_sector(n, (unsigned)c->sector[0]);
        if (!dest || (size_t)c->index[0] >= dest->segment_count) return 0;
        *next = (GpsRetailStep){(uint16_t)c->sector[0], (uint16_t)c->index[0],
                                (unsigned char)(at.direction ^ ((f >> 23) & 1u))};
        *flags = f;
        return 2;
    }
    if (at.direction) {
        if ((size_t)at.segment + 1 >= sector->segment_count || at.segment == UINT16_MAX) return 0;
        *next = (GpsRetailStep){at.sector, (uint16_t)(at.segment + 1), at.direction};
    } else {
        if (!at.segment) return 0;
        *next = (GpsRetailStep){at.sector, (uint16_t)(at.segment - 1), at.direction};
    }
    *flags = 0;
    return 1;
}

static int camera_same_step(GpsRetailStep a, GpsRetailStep b) {
    return a.sector == b.sector && a.segment == b.segment && a.direction == b.direction;
}

static double camera_authored(const CrashRoadSample *s) {
    return (double)s->road.line[s->step.direction ? 0 : 1] *
           fmax(s->road.left_width, s->road.right_width) / 128.0;
}

static void camera_sample_xy(const CrashRoadSample *s, double *x, double *y) {
    const RoadSegment *r = &s->road;
    double lateral = camera_authored(s) + s->adjustment;
    *x = (double)r->x + s->along * (double)r->dir_x + lateral * r->dir_y;
    *y = (double)r->y + s->along * (double)r->dir_y - lateral * r->dir_x;
}

static void camera_unit(double *x, double *y) {
    double len = hypot(*x, *y);
    if (len == 0) { *x = 1; *y = 0; }
    else { *x /= len; *y /= len; }
}

static int camera_smooth(const GpsRetailNetwork *n, CrashRoadSample *path,
                         size_t count, size_t start) {
    if (!n || !path || count > CRASH_ROAD_CAP || start > count) return 0;
    float adjusted[CRASH_ROAD_CAP];
    for (size_t i = 0; i < count; i++) adjusted[i] = path[i].adjustment;
    size_t a = start;
    while (a < count && path[a].along != 0) a++;
    while (a < count) {
        size_t b = a + 1;
        while (b < count && path[b].along != 0) b++;
        if (b == count) break;
        if (b == a + 1) { a = b; continue; }
        double length = (double)path[b].station - path[a].station;
        if (!(length > 0) || !isfinite(length)) return 0;
        double ax, ay, bx, by, ux, uy, vx, vy;
        camera_sample_xy(&path[a], &ax, &ay);
        camera_sample_xy(&path[b], &bx, &by);
        /* At the start use the opposite road direction. Else the point
         * just before A, even an interpolated one, sets the approach. */
        if (a) {
            CrashRoadSample previous = path[a-1];
            previous.adjustment = adjusted[a-1];
            double px, py;
            camera_sample_xy(&previous, &px, &py);
            ux = ax - px; uy = ay - py;
        } else {
            GpsRetailStep opposite = path[a].step;
            RoadSegment road;
            const RoadSector *sector;
            opposite.direction ^= 1;
            if (!camera_oriented(n, opposite, &road, &sector)) return 0;
            ux = road.dir_x; uy = road.dir_y;
        }
        /* The far end looks past intermediate samples to the next origin. */
        size_t c = b + 1;
        while (c < count && path[c].along != 0) c++;
        if (c < count) {
            double cx, cy;
            camera_sample_xy(&path[c], &cx, &cy);
            vx = cx - bx; vy = cy - by;
        } else { vx = path[b].road.dir_x; vy = path[b].road.dir_y; }
        camera_unit(&ux, &uy); camera_unit(&vx, &vy);
        ux *= .75 * length; uy *= .75 * length;
        vx *= .75 * length; vy *= .75 * length;
        for (size_t j = a + 1; j < b; j++) {
            const CrashRoadSample *s = &path[j];
            double t = ((double)s->station - path[a].station) / length;
            if (!(t > 0 && t < 1)) return 0;
            /* Project the Hermite curve onto this sample's right normal. */
            double h = t*t*(3-2*t), u = t*(1-t)*(1-t), v = t*t*(1-t);
            double x = ax + (bx-ax)*h + ux*u - vx*v;
            double y = ay + (by-ay)*h + uy*u - vy*v;
            double rawx = (double)s->road.x + s->along * (double)s->road.dir_x;
            double rawy = (double)s->road.y + s->along * (double)s->road.dir_y;
            double offset = (x-rawx)*s->road.dir_y - (y-rawy)*s->road.dir_x - camera_authored(s);
            if (!isfinite(offset) || fabs(offset) > FLT_MAX) return 0;
            adjusted[j] = (float)offset;
        }
        a = b;
    }
    for (size_t i = 0; i < count; i++) path[i].adjustment = adjusted[i];
    return 1;
}

static size_t camera_walk(const GpsRetailNetwork *n, GpsRetailStep at,
                          float first_along, float speed_mps,
                          CrashRoadSample path[CRASH_ROAD_CAP], size_t prefix,
                          double initial_station) {
    if (!n || !path || prefix >= CRASH_ROAD_CAP || !n->roads.sectors || !n->roads.segments ||
        (n->connection_count && !n->connections) || !isfinite(first_along) ||
        first_along < 0 || fmodf(first_along, 8.0f) != 0) return 0;
    if (!isfinite(speed_mps) || speed_mps < 0) return 0;
    const double limit = fmax(125.0, 2.0 * speed_mps);
    GpsRetailStep visited[CRASH_ROAD_CAP + 100];
    size_t visited_count = 0, count = prefix;
    for (size_t i = 0; i < prefix; i++) {
        if (!visited_count || !camera_same_step(visited[visited_count-1], path[i].step))
            visited[visited_count++] = path[i].step;
    }
    if (visited_count && camera_same_step(visited[visited_count-1], at)) visited_count--;
    double base = initial_station - first_along;
    for (;;) {
        RoadSegment road;
        const RoadSector *sector;
        if (!camera_oriented(n, at, &road, &sector)) break;
        int seen = 0;
        for (size_t i = 0; i < visited_count; i++) seen |= camera_same_step(visited[i], at);
        if (seen || visited_count == sizeof visited / sizeof visited[0]) break;
        visited[visited_count++] = at;

        GpsRetailStep next = at;
        uint32_t flags = 0;
        int kind = camera_next(n, at, sector, &next, &flags);
        double length = 0;
        if (kind) {
            for (int skips = 0;; skips++) {
                RoadSegment target;
                const RoadSector *target_sector;
                if (!camera_oriented(n, next, &target, &target_sector)) { kind = 0; break; }
                double dx = (double)target.x - road.x, dy = (double)target.y - road.y;
                length = kind == 2 && (flags & (1u << 26)) ? hypot(dx, dy) :
                         dx * road.dir_x + dy * road.dir_y;
                if (!isfinite(length) || length > FLT_MAX) { kind = 0; break; }
                if (kind != 2 && length <= 0) { kind = 0; break; }
                if (kind != 2 || length >= 3.0) break;
                /* Several sectors can meet on the same spot. Continue
                 * measuring from the last accepted road, even across a
                 * backward or coincident link. */
                if (skips >= 100) { kind = 0; break; }
                int duplicate = 0;
                for (size_t i = 0; i < visited_count; i++) duplicate |= camera_same_step(visited[i], next);
                if (duplicate || visited_count == sizeof visited / sizeof visited[0]) { kind = 0; break; }
                visited[visited_count++] = next;
                uint32_t ignored;
                if (!camera_next(n, next, target_sector, &next, &ignored)) { kind = 0; break; }
            }
        }
        if (!kind) length = 0;
        road.length = (float)length;
        double sample_end = floor(length / 8.0) * 8.0;
        double along = count == prefix ? first_along : 0;
        if (count == prefix && along > 0 && (length == 0 || along >= sample_end)) return prefix;
        for (;;) {
            if (along > 0 && along >= sample_end) break;
            double station = base + along;
            if (!isfinite(station) || station > FLT_MAX ||
                (count && (float)station <= path[count-1].station)) goto done;
            path[count++] = (CrashRoadSample){.road = road, .along = (float)along,
                                             .station = (float)station, .step = at};
            /* The range test happens at road points after interpolation.
             * Even a fast approach keeps enough room to look two seconds ahead. */
            if (count == CRASH_ROAD_CAP || (count >= 10 && along == 0 && station > limit))
                goto done;
            along += 8.0;
        }
        if (!kind) break;
        base += length;
        if (!isfinite(base)) break;
        at = next;
    }
done:
    return count;
}

size_t crash_camera_road(const GpsRetailNetwork *n, GpsRetailStep at,
                         float first_along, float speed_mps,
                         CrashRoadSample path[CRASH_ROAD_CAP]) {
    size_t count = camera_walk(n, at, first_along, speed_mps, path, 0, 0);
    return camera_smooth(n, path, count, 0) ? count : 0;
}

static int sample_ok(const CrashRoadSample *sample) {
    const RoadSegment *r = &sample->road;
    return isfinite(r->x) && isfinite(r->y) && isfinite(r->z) &&
           isfinite(r->length) && r->length >= 0 &&
           isfinite(r->left_width) && r->left_width >= 0 &&
           isfinite(r->right_width) && r->right_width >= 0 &&
           isfinite(r->dir_x) && isfinite(r->dir_y) &&
           (r->dir_x != 0 || r->dir_y != 0) &&
           isfinite(sample->along) && sample->along >= 0 && sample->along <= r->length &&
           isfinite(sample->station) && sample->step.direction <= 1 &&
           isfinite(sample->adjustment);
}

static int camera_path_ok(const CrashRoadSample *path, size_t count) {
    if (!path || count == 0 || count > CRASH_ROAD_CAP) return 0;
    for (size_t i = 0; i < count; i++) {
        if (!sample_ok(&path[i]) || (i && path[i].station <= path[i-1].station)) return 0;
    }
    return 1;
}

static double cross2(double ax, double ay, double bx, double by) {
    return ax * by - ay * bx;
}

static int crosses_width(const CrashRoadSample *sample, const float player[3],
                         const float eye[3]) {
    const RoadSegment *r = &sample->road;
    double x = (double)r->x + (double)sample->along * r->dir_x;
    double y = (double)r->y + (double)sample->along * r->dir_y;
    double left_x = x - (double)r->left_width * r->dir_y;
    double left_y = y + (double)r->left_width * r->dir_x;
    double width_x = ((double)r->left_width + r->right_width) * r->dir_y;
    double width_y = -((double)r->left_width + r->right_width) * r->dir_x;
    double ray_x = (double)eye[0] - player[0], ray_y = (double)eye[1] - player[1];
    double det = cross2(ray_x, ray_y, width_x, width_y);
    if (fabs(det) <= 0.001) return 0;
    double offset_x = left_x - player[0], offset_y = left_y - player[1];
    double t = cross2(offset_x, offset_y, width_x, width_y) / det;
    double u = cross2(offset_x, offset_y, ray_x, ray_y) / det;
    return t >= 0 && t <= 1 && u >= 0 && u <= 1;
}

static size_t camera_nearest_sample(const CrashRoadSample *path, size_t count,
                                    const float player[3]) {
    size_t nearest = 0;
    double best = DBL_MAX;
    for (size_t i = 0; i < count;) {
        const RoadSegment *r = &path[i].road;
        double x, y;
        camera_sample_xy(&path[i], &x, &y);
        double dx = x - player[0], dy = y - player[1];
        double horizontal = fmin(hypot(dx, dy), 99999.0);
        double score = horizontal + 10.0 * fabs((double)player[2] - r->z);
        if (score < best) { best = score; nearest = i; }
        int skip = (int)(horizontal * 0.02) - 2;
        i += 1 + (size_t)(skip > 0 ? skip : 0);
    }
    return nearest;
}

int crash_camera_retain(const CrashRoadSample *path, size_t count,
                        const float player[3], float half_width, size_t *first) {
    if (!first || !point_ok(player) || !isfinite(half_width) || half_width < 0 ||
        !camera_path_ok(path, count)) return 0;
    size_t nearest = camera_nearest_sample(path, count, player);
    const CrashRoadSample *sample = &path[nearest];
    const RoadSegment *r = &sample->road;
    double dx = (double)player[0] - r->x, dy = (double)player[1] - r->y;
    double station = (double)sample->station + dx * r->dir_x + dy * r->dir_y - sample->along;
    if (station < (double)path[0].station - 50.0 || station > path[count-1].station) return 0;
    /* The line adjustment moves both the car and road edge equally in
     * the lateral comparison, so the raw offset gives the same result. */
    double lateral = dx * r->dir_y - dy * r->dir_x;
    if (lateral < -(double)r->left_width - half_width ||
        lateral > (double)r->right_width + half_width) return 0;
    *first = nearest;
    return 1;
}

int crash_camera_track(const GpsRetailNetwork *n, CrashRoadTracker *state,
                       const CrashRoadMotion *motion, float speed_mps,
                       const float forward[2], float half_width, int snapshot) {
    if (!state) return CRASH_TRACK_NONE;
    if (!n || !n->roads.sectors || !n->roads.segments ||
        (n->connection_count && !n->connections) || !camera_motion_ok(motion) || !forward ||
        !isfinite(speed_mps) || speed_mps < 0 || !isfinite(half_width) || half_width < 0 ||
        !isfinite(forward[0]) || !isfinite(forward[1]) || state->count > CRASH_ROAD_CAP ||
        (state->count && !camera_path_ok(state->path, state->count))) goto fail;
    GpsRetailStep start = {0};
    if (state->count) {
        if (snapshot) for (size_t i = 0; i < state->count; i++) {
            double v = trunc((double)state->path[i].adjustment * 128.0) / 128.0;
            if (!isfinite(v) || fabs(v) > FLT_MAX) goto fail;
            state->path[i].adjustment = (float)v;
        }
        GpsRetailStep head = state->path[0].step;
        int direction = crash_camera_direction(n, head, motion, speed_mps, forward);
        if (direction < 0) goto fail;
        int turn = direction != head.direction;
        head.direction = (unsigned char)direction;
        int sign = crash_camera_signpost(n, head, motion, &start);
        size_t first;
        if (!turn && sign == CRASH_ROAD_KEEP &&
            crash_camera_retain(state->path, state->count, motion->player, half_width, &first)) {
            /* The ordinary controller keeps the selected point at index zero.
             * A partial tail at capacity must be rebuilt from an origin. */
            if (first) {
                state->count -= first;
                memmove(state->path, state->path + first, state->count * sizeof state->path[0]);
                float base = state->path[0].station;
                for (size_t i = 0; i < state->count; i++) state->path[i].station -= base;
            }
            while (state->count && state->path[state->count-1].along >= .001f) state->count--;
            if (!state->count) {
                start = state->path[0].step;
                goto rebuild;
            }
            size_t retained = state->count;
            double limit = fmax(125.0, 2.0 * speed_mps);
            if ((state->count < 10 || state->path[state->count-1].station <= limit) &&
                state->path[state->count-1].along == 0) {
                CrashRoadSample last = state->path[state->count-1];
                size_t prefix = state->count - 1;
                size_t count = camera_walk(n, last.step, 0, speed_mps, state->path, prefix, last.station);
                if (count < retained) goto fail;
                state->path[prefix].adjustment = last.adjustment;
                state->count = count;
            }
            /* Start one sample before the last two retained origins. This
             * also refreshes the last completed span after a snapshot. */
            size_t refit = retained - 1, origins = 0;
            for (;;) {
                if (state->path[refit].along == 0 && ++origins == 2) break;
                if (!refit) break;
                refit--;
            }
            if (refit) refit--;
            if (!camera_smooth(n, state->path, state->count, refit)) goto fail;
            return CRASH_TRACK_KEPT;
        }
        if (sign != CRASH_ROAD_CHANGE &&
            !crash_camera_locate(n, sign == CRASH_ROAD_RELOCATE ? -1 : head.sector,
                                 direction, motion, &start)) goto fail;
    } else if (!crash_camera_locate(n, -1, 0, motion, &start)) goto fail;
rebuild:
    state->count = crash_camera_road(n, start, 0, speed_mps, state->path);
    if (state->count) return CRASH_TRACK_NEW;
fail:
    state->count = 0;
    return CRASH_TRACK_NONE;
}

int crash_camera_pick(const CrashRoadSample *path, size_t count,
                      const float player[3], const float velocity[3],
                      CrashCameraShot *out) {
    if (!out || !point_ok(player) || !point_ok(velocity) || !camera_path_ok(path, count)) return 0;
    size_t nearest = camera_nearest_sample(path, count, player);
    size_t first = nearest;
    while (first < count) {
        const RoadSegment *r = &path[first].road;
        double dx = (double)player[0] - ((double)r->x + (double)path[first].along * r->dir_x);
        double dy = (double)player[1] - ((double)r->y + (double)path[first].along * r->dir_y);
        if (dx * r->dir_x + dy * r->dir_y <= 0) break;
        first++;
    }
    if (first == count) return 0;
    size_t last = first;
    while (last < count && (double)path[last].station - path[first].station < 75.0) last++;
    if (last == count || last - first < 4) return 0;
    size_t chosen = last - first == 4 ? last : last - 2;
    float left[3], right[3];
    if (!crash_camera_eye(&path[chosen].road, path[chosen].along, -1, left) ||
        !crash_camera_eye(&path[chosen].road, path[chosen].along, 1, right)) return 0;
    double ldot = 0, rdot = 0;
    for (int i = 0; i < 3; i++) {
        ldot += ((double)left[i] - player[i]) * velocity[i];
        rdot += ((double)right[i] - player[i]) * velocity[i];
    }
    int side = ldot < rdot ? -1 : 1;
    const float *candidate = side < 0 ? left : right;
    for (size_t i = first; i < chosen; i++) {
        if (!crosses_width(&path[i], player, candidate)) { side = -side; break; }
    }
    CrashCameraShot shot = { .first = first, .last = last, .chosen = chosen, .side = side };
    memcpy(shot.eye, side < 0 ? left : right, sizeof shot.eye);
    *out = shot;
    return 1;
}

int crash_camera_frame(const float eye[3], const float player[3], int side, CamPose *out) {
    if (!out || !point_ok(eye) || !point_ok(player) || (side != -1 && side != 1)) return 0;
    float x = player[0] - eye[0], y = player[1] - eye[1], z = player[2] - eye[2];
    if (x == 0 && y == 0) return 0;
    float distance = sqrtf(x*x + y*y + z*z);
    if (!isfinite(distance) || distance <= 0) return 0;

    /* Frame the moving car in the fixed 20 degree lens. The lateral
     * shift follows the horizontal part of the sight line. The lift
     * uses its full length, including the height difference. */
    CamPose pose = { .view = CAM_FAR, .up = {0, 0, 1}, .znear = 0.5f,
                     .fov_bau = (int)(CAM_BAU_PER_TURN * 20.0f / 360.0f) };
    float half = tanf(0.5f * CAM_BAU_TO_RAD(pose.fov_bau));
    float shift = -side * 0.4f * half;
    float aim[3] = { x - y * shift, y + x * shift, z + distance * 0.2f * half };
    float length = sqrtf(aim[0]*aim[0] + aim[1]*aim[1] + aim[2]*aim[2]);
    if (!isfinite(length) || length <= 0) return 0;
    for (int i = 0; i < 3; i++) {
        pose.eye[i] = eye[i];
        pose.look[i] = eye[i] + aim[i] / length;
    }
    *out = pose;
    return 1;
}
