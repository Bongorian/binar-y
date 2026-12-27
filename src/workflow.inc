// SONG -> tracks of one bar -> GRID. Count rows, not repetitions.
unsigned flow_refs(const Machine *m,unsigned t,unsigned slot) {
    unsigned n=0;
    for (unsigned r=0;r<m->song.length;r++) {
        const Entry *e=&m->song.row[r];
        for (unsigned j=0;j<e->bars;j++)
            if (row_slot(m,e,t,j)==slot) { ++n; break; }
    }
    return n;
}
static void parts_open(Machine *m) {
    m->flow.page=PARTS_VIEW;
    m->flow.error=m->flow.linked=m->bits=m->sound_page=m->notice=0;
    if (m->flow.bar>=m->song.row[m->song.pos].bars) m->flow.bar=0;
    m->song.mode=1;
    song_select(m,m->song.pos);
}
static void parts_grid(Machine *m,int fork) {
    Workflow *w=&m->flow;
    Entry *e=&m->song.row[m->song.pos];
    unsigned t=m->track,slot=row_slot(m,e,t,w->bar);
    if (fork) {
        // Reserve every destination before touching the song. Alternating
        // A/B rows need a free pair so that their bit masks keep working.
        unsigned alt=0,dst=SLOTS,scene=e->scene;
        for (unsigned j=0;j<e->bars;j++) alt|=row_slot(m,e,t,j)!=slot;
        for (unsigned d=1;d<SLOTS;d++) {
            unsigned k=(slot+d)%SLOTS;
            if (alt && ((k^slot)&1 || !available(m,k^1))) continue;
            if (available(m,k)) { dst=k; break; }
        }
        if (dst==SLOTS) { w->error=1; return; }
        if (scene) {
            unsigned i=0;
            while (i<SCENES && (m->scenes.used&(1u<<i))) ++i;
            if (i==SCENES) { w->error=2; return; }
            m->scenes.bank[i]=m->scenes.bank[scene-1];
            m->scenes.bank[i].slot[t]=dst;
            m->scenes.used|=1u<<i;
            e->scene=i+1;
        } else if (alt) {
            m->bank[t][dst^1]=m->bank[t][slot^1];
            e->part[t].pair=dst>>1;
        } else e->part[t]=part_for(dst);
        m->bank[t][dst]=m->bank[t][slot];
        m->history=0;
        m->changed=1;
    }
    for (unsigned i=0;i<TRACKS;i++)
        m->tracks[i].next=m->tracks[i].slot=row_slot(m,e,i,w->bar);
    m->cursor=m->song.mode=m->song.ended=m->bits=w->page=0;
    w->linked=1;
    w->error=0;
}
static void take_bar(Machine *m) {
    Workflow *w=&m->flow;
    unsigned id=m->scenes.current;
    if (!w->armed || w->full) return;
    if (w->skip) { w->skip=0; return; }
    if (!id) return;
    unsigned n=w->count;
    if (n && w->run[n-1].scene==id && w->run[n-1].bars<MAX_BARS)
        ++w->run[n-1].bars;
    else if (n<SONG_ROWS) {
        w->run[n].scene=id;
        w->run[n].bars=1;
        w->count=n+1;
    } else w->full=1;
}
static void take_finish(Machine *m) {
    Workflow *w=&m->flow;
    if (!w->armed) return;
    w->armed=0;
    w->page=TAKE_VIEW;
    w->bar=w->error=m->studio=m->motion_page=m->sound_page=m->tone_pick=0;
    if (m->play.page) instrument_reset(m);
}
static void take_apply(Machine *m,int append) {
    Workflow *w=&m->flow;
    if (!w->count) return;
    unsigned base=append?m->song.length:0;
    if (w->count+base>SONG_ROWS) { w->error=3; w->confirm=0; return; }
    snapshot(&m->undo,m,m->track);
    m->history=1;
    if (!append) m->song=(Song){.loop=1};
    for (unsigned j=0;j<w->count;j++)
        m->song.row[base+j]=(Entry){.scene=w->run[j].scene,.bars=w->run[j].bars};
    m->song.length=base+w->count;
    m->song.mode=m->changed=1;
    m->song.ended=m->bits=0;
    *w=(Workflow){0};
    song_select(m,base);
}

static const unsigned pen_max[]={12,8,128,128,100,8,9};
unsigned pen_read(const Machine *m,unsigned i) {
    const Pattern *p=&m->bank[m->track][m->tracks[m->track].slot];
    const Motion *v=&p->motion;
    switch (m->flow.lane) {
    case PEN_NOTE:return p->note[i];
    case PEN_GATE:return p->note[i]?gate_units((p->locks&(1u<<i))?p->stored[i]:p->live):0;
    case PEN_FILTER:return v->mod[CUTOFF][i];
    case PEN_MOD:return v->mod[DEPTH][i];
    case PEN_CHANCE:return 100-v->rhythm.step[i].skip;
    case PEN_REPEAT:return 1+v->rhythm.step[i].extra;
    default:return v->send[i];
    }
}
static void pen_write(Machine *m,unsigned i,unsigned value) {
    Pattern *p=current(m);
    Motion *v=&p->motion;
    unsigned bit=1u<<i;
    if (m->flow.lane==PEN_GATE && !p->note[i]) return;
    if (m->flow.lane==PEN_REPEAT && !value) value=1;
    if (m->flow.lane==PEN_GATE && !value) value=1;
    if (pen_read(m,i)==value) return;
    if (!m->flow.drag) {
        snapshot(&m->undo,m,m->track);
        m->flow.drag=m->history=1;
    }
    if (value && (m->flow.lane==PEN_FILTER || m->flow.lane==PEN_MOD) && !v->filter)
        v->filter=1;
    switch (m->flow.lane) {
    case PEN_NOTE:p->note[i]=value; if (!value) p->locks&=~bit; break;
    case PEN_GATE:
        p->stored[i]=*patch_at(p,i);
        p->stored[i].gate=value&7;
        p->locks|=bit;
        break;
    case PEN_FILTER:v->mod[CUTOFF][i]=value; break;
    case PEN_MOD:v->mod[DEPTH][i]=value; break;
    case PEN_CHANCE:v->rhythm.step[i].skip=100-value; break;
    case PEN_REPEAT:v->rhythm.step[i].extra=value-1; break;
    default:v->send[i]=value; break;
    }
    m->changed=1;
}

#define FK(key) (1ull<<(key))
// Edit the sounding pattern, with the opposite side visible as a ghost.
// The live pad scanner is disabled while this page owns the matrix.
static void beat_page(Machine *m) {
    Workflow *w=&m->flow;
    w->last=0; w->page=BEAT_VIEW; w->beat=1; w->add=w->error=w->drag=0; w->old=16;
    if (w->linked) {
        Entry *e=m->song.row+m->song.pos;
        m->scenes.song_fx=m->fx; w->saved=m->muted;
        if (e->scene) {
            Scene *c=&m->scenes.bank[e->scene-1];
            m->muted=c->muted; m->fx=c->fx;
        } else m->muted|=e->silent;
    }
}
static void beat_note(Machine *m,unsigned i,unsigned n) {
    Pattern *p=current(m);
    if (p->note[i]==n) return;
    if (!m->flow.drag) {
        snapshot(&m->undo,m,m->track);
        m->history=m->flow.drag=1;
    }
    p->note[i]=n;
    if (!n) p->locks&=~(1u<<i);
    m->changed=1;
}
static void beat_commit(Machine *m) {
    Workflow *w=&m->flow;
    unsigned i=0;
    while (i<SCENES && (m->scenes.used&(1u<<i))) ++i;
    if (i==SCENES || m->song.length==SONG_ROWS) {
        w->error=i==SCENES?2:3; w->add=0; return;
    }
    Scene *scene=&m->scenes.bank[i];
    scene->muted=m->muted; scene->fx=m->fx;
    for (unsigned t=0;t<TRACKS;t++) scene->slot[t]=m->tracks[t].slot;
    m->scenes.used|=1u<<i;
    Entry *e=&m->song.row[m->song.length++];
    *e=(Entry){.bars=w->add,.scene=i+1};
    for (unsigned b=0;b<w->add;b++) e->shift[b]=song_shift(m);
    w->last=i+1; w->add=0; m->history=0; m->changed=1;
}
static void beat_key(Machine *m,uint64_t k) {
    Workflow *w=&m->flow;
    Track *tr=&m->tracks[m->track];
    unsigned i=m->cursor,n=current(m)->note[i];
    w->old=16; w->drag=w->last=w->error=0;
    if (k==FK(SPACE5)) { w->add=0; edit(m,FK(V)); return; }
    if (w->add) {
        if (k==FK(BACK)) w->add=0;
        if (k==FK(LEFT) && w->add>1) --w->add;
        if (k==FK(RIGHT) && w->add<16) ++w->add;
        if (k==FK(ENTER)) beat_commit(m);
        return;
    }
    if (k==FK(BACK) || k==FK(N) || k==FK(EIWA)) {
        if (m->playing) edit(m,FK(V));
        if (w->linked) {
            m->fx=m->scenes.song_fx; m->muted=w->saved;
            for (unsigned t=0;t<TRACKS;t++)
                m->tracks[t].next=m->tracks[t].slot=row_slot(m,&m->song.row[m->song.pos],t,w->bar);
        }
        w->page=w->beat=0;
        if (k==FK(EIWA) && m->song.length) {
            w->linked=0; m->song.mode=1; song_select(m,m->song.length-1);
        }
    } else if (k==FK(LIST_KEY)) {
        for (unsigned t=0;t<TRACKS;t++)
            if (m->tracks[t].next!=m->tracks[t].slot) { w->error=4; return; }
        w->add=4;
    } else if (k==FK(P)) w->page=DRAW_VIEW;
    else if (k==FK(LEFT) || k==FK(RIGHT)) m->cursor=(i+(k==FK(LEFT)?15:1))&15;
    else if (k==FK(UP) || k==FK(SPACE_OR_DOWN)) m->track=(m->track+(k==FK(UP)?7:1))&7;
    else if (k==FK(ENTER) || k==FK(ERASE)) beat_note(m,i,n || k==FK(ERASE)?0:1);
    else if (k==FK(Z) || k==FK(X)) beat_note(m,i,n?1+(n-1+(k==FK(X)?1:11))%12:1);
    else if (k==FK(FLIP)) {
        tr->next^=1;
        if (!m->playing) tr->slot=tr->next;
    } else if (k==FK(S_OR_O) || k==FK(KEY_B)) {
        if (!available(m,tr->slot^1)) w->error=1;
        else {
            snapshot(&m->undo,m,m->track);
            Pattern *src=current(m),*dst=&m->bank[m->track][tr->slot^1];
            if (k==FK(KEY_B)) {
                // Complement the audible span, without copying locks or probability.
                *dst=(Pattern){.live=src->live};
                dst->motion.rhythm.length=src->motion.rhythm.length;
                dst->motion.rhythm.pulses=src->motion.rhythm.pulses;
                for (unsigned j=0;j<steps_in(src->motion.rhythm.length);j++)
                    if (!src->note[j]) dst->note[j]=n?n:1;
                w->error=8;
            } else { *dst=*src; w->error=5; }
            m->history=m->changed=1;
        }
    } else for (unsigned t=0;t<TRACKS;t++) {
        if (k==FK(pads[2].code[0][t])) { m->muted^=1u<<t; if (!w->linked) m->changed=1; }
        if (k==FK(pads[2].code[1][t])) m->track=t;
    }
}
static int beat_touch(Machine *m,int x,int y,int edge) {
    Workflow *w=&m->flow;
    if (edge) {
        w->old=16; w->drag=w->last=w->error=0;
        if (w->add || y<BEAT_Y || y>=BEAT_Y+8*BEAT_DY || x<24 || x>=830) return 0;
        m->track=(y-BEAT_Y)/BEAT_DY;
        if (x<70) { beat_key(m,FK(pads[2].code[0][m->track])); return 1; }
        if (x<158) return 1;
        if (x<215) { beat_key(m,FK(FLIP)); return 1; }
        if (x<BEAT_X) return 1;
        w->previous=!current(m)->note[(x-BEAT_X)/BEAT_DX];
    } else if (w->old==16) return 0;
    int i=bound((x-BEAT_X)/BEAT_DX,0,15);
    if (w->old==i) return 0;
    int j=w->old==16?i:w->old;
    for (;;) {
        if (!w->previous || !current(m)->note[j]) beat_note(m,j,w->previous);
        if (j==i) break;
        j+=j<i?1:-1;
    }
    m->cursor=w->old=i;
    return 1;
}

static int flow_key(Machine *m,uint64_t k) {
    Workflow *w=&m->flow;
    Song *s=&m->song;
    if (!m->column5 || m->home || m->sampler.open || m->play.page || m->motion_page ||
        m->tone_pick || m->route_page || m->scene_pick || m->bits || (!m->playing && m->sound_page) || m->studio) return 0;
    if (w->beat && k==FK(TEMPO_DEC) && !w->add) {
        w->drag=0; w->old=16; w->last=0;
        if (m->history && !m->undo.song.mode && m->undo.track==m->track) {

            for (unsigned j=0;j<SLOTS;j++) {
                Pattern tmp=m->bank[m->track][j];
                m->bank[m->track][j]=m->undo.bank[j]; m->undo.bank[j]=tmp;
            }
            m->history=3-m->history; m->changed=1;
            w->error=m->history==2?6:7;
        }
        return 1;
    }
    if (w->page==BEAT_VIEW) { beat_key(m,k); return 1; }
    if (w->beat && k==FK(SPACE5)) { w->old=16; w->drag=0; edit(m,FK(V)); return 1; }
    if (m->playing && !w->beat) {
        if (k!=FK(LIST_KEY) || m->fx_page) return 0;
        if (w->armed) w->armed=w->count=0;
        else {
            w->count=w->full=m->scenes.armed=0;
            w->armed=w->skip=1;
        }
        return 1;
    }
    if (w->page==TAKE_VIEW) {
        if (k==FK(BACK)) {
            // With a replace armed, BACK first cancels the arm; only an
            // unarmed BACK discards the take.
            if (w->confirm) w->confirm=0;
            else *w=(Workflow){0};
        }
        else if (k==FK(ENTER)) {
            // Replacing the whole song is the one destructive primary-key
            // action in the flow pages: the first ENTER arms it, the
            // second applies. APPEND (A) stays single-press.
            if (w->confirm) take_apply(m,0);
            else w->confirm=1;
        }
        else if (k==FK(A)) take_apply(m,1);
        else if (k==FK(RIGHT) && w->bar+8<w->count) w->bar+=8;
        else if (k==FK(LEFT) && w->bar>=8) w->bar-=8;
        return 1;
    }
    if (w->page==PARTS_VIEW) {
        Entry *e=s->row+s->pos;
        w->error=0;
        if (k==FK(BACK)) w->page=0;
        else if (k==FK(ENTER) || k==FK(S_OR_O)) parts_grid(m,k==FK(S_OR_O));
        else if (k==FK(UP) || k==FK(SPACE_OR_DOWN)) m->track=(m->track+(k==FK(UP)?7:1))&7;
        else if (k==FK(LEFT) || k==FK(RIGHT))
            w->bar=(w->bar+(k==FK(LEFT)?e->bars-1:1))%e->bars;
        else if (k==FK(Z) || k==FK(X)) {
            int x=e->shift[w->bar]+(k==FK(Z)?-1:1);
            if (x>=-8 && x<=7) { e->shift[w->bar]=x; m->changed=1; m->history=0; }
        } else for (unsigned t=0;t<TRACKS;t++) if (k==FK(pads[2].code[0][t])) {
            m->track=t; parts_grid(m,0); break;
        }
        return 1;
    }
    if (w->page==DRAW_VIEW) {
        w->old=16; w->drag=0;
        if (k==FK(BACK) || k==FK(P)) { w->page=w->beat?BEAT_VIEW:0; w->fine=0; }
        else if (k==FK(SHIFT)) w->fine^=1;
        else if (k==FK(B_OR_M)) {
            static const uint8_t tab[]={MOTION_MIDI,MOTION_GROOVE,MOTION_MOD,MOTION_MOD,MOTION_TRIG,MOTION_TRIG,MOTION_MIDI};
            static const uint8_t lane[]={VELOCITY,NUDGE,CUTOFF,DEPTH,CHANCE,RATCHET,VELOCITY};
            w->detail=m->motion_page=1; w->page=0;
            m->motion_tab=tab[w->lane]; m->lane=lane[w->lane]; m->notice=0;
        }
        else if (k==FK(G) || k==FK(H)) {
            int n=pen_read(m,m->cursor),step=pen_max[w->lane]>16?8:4;
            pen_write(m,m->cursor,bound(n+(k==FK(G)?-step:step),0,pen_max[w->lane]));
        }
        else if (k==FK(TEMPO_DEC) && m->history && !m->undo.song.mode && m->undo.track==m->track &&
                 m->undo.tracks[m->track].slot==m->tracks[m->track].slot) edit(m,FK(BACK));
        else if (k==FK(ENTER) && w->lane==PEN_SEND) {
            m->fx.enabled^=1u<<m->track;
            m->changed=1;
        }
        else if (k==FK(LEFT) || k==FK(RIGHT)) m->cursor=(m->cursor+(k==FK(LEFT)?15:1))&15;
        else if (k==FK(UP) || k==FK(SPACE_OR_DOWN) || k==FK(ERASE)) {
            int n=pen_read(m,m->cursor)+(k==FK(UP)?1:-1);
            if (k==FK(ERASE)) n=w->lane==PEN_CHANCE?100:w->lane==PEN_GATE?8:0;
            if (n>=0 && n<=(int)pen_max[w->lane]) pen_write(m,m->cursor,n);
        } else for (unsigned i=0;i<PEN_COUNT;i++)
            if (k==FK(pads[2].code[0][i])) w->lane=i;
        return 1;
    }
    if (s->mode && k==FK(MUTE_TRACK) && s->length) {
        w->bar=0; parts_open(m); return 1;
    }
    if (!s->mode && k==FK(N)) { beat_page(m); return 1; }
    if (!s->mode && k==FK(P)) { w->page=DRAW_VIEW; w->old=16; return 1; }
    if (w->linked && (k==FK(HOME_KEY) || k==FK(TOOLS_KEY))) w->linked=0;
    if (w->linked && (k==FK(BACK) || k==FK(EIWA))) { parts_open(m); return 1; }
    if (w->linked && (k==FK(FLIP) || k==FK(Z) || k==FK(X) || k==FK(S_OR_O))) return 1;
    return 0;
}

int flow_touch(Machine *m,unsigned x,unsigned y,int edge) {
    Workflow *w=&m->flow;
    if (edge && grid_touchable(m) && x<854 && x%427>=24 && x%427<408 && y>=77 && y<393) {
        Track *tr=&m->tracks[m->track];
        if ((w->linked || m->playing) && x/427!=(tr->slot&1u)) return 0;
        if (y<130) {
            if (!m->playing) tr->next=tr->slot=(tr->slot&~1u)|(x/427);
            unsigned local=x%427-24;
            if (y>=86 && y<119 && local>=GRID_TONE_X && local<GRID_TONE_X+GRID_TONE_W)
                tone_open(m,TONE_MAIN);
            return 1;
        }
        if (y<133) return 0;
        unsigned dx=x%427-24,dy=y-133;
        if (dx%96>=91 || dy%65>=60) return 0;
        if (!m->playing) tr->next=tr->slot=(tr->slot&~1u)|(x/427);
        m->cursor=4*(dy/65)+dx/96;
        if (dx%96>=GRID_LOCK_X && dx%96<GRID_LOCK_X+GRID_LOCK_W && dy%65>=GRID_LOCK_Y &&
            dy%65<GRID_LOCK_Y+GRID_LOCK_H && current(m)->note[m->cursor]) {
            tone_open(m,TONE_STEP);
            return 1;
        }
        edit(m,1u<<(current(m)->note[m->cursor]?D:C));
        return 1;
    }
    if (w->page==BEAT_VIEW) return beat_touch(m,x,y,edge);
    if (!m->column5 || (m->playing && !w->beat) || m->home || m->bits || m->sampler.open ||
        m->scene_pick || m->tone_pick || m->play.page || m->motion_page || m->route_page) return 0;
    if (w->page==PARTS_VIEW) {
        if (!edge) return 0;
        if (y>=437 && y<465 && x>=24 && x<140) { parts_grid(m,0); return 1; }
        if (x>=24 && x<830 && y>=114 && y<410) {
            m->track=(y-114)/37;
            if (x>=230 && x<726 && (x-230)/31<m->song.row[m->song.pos].bars)
                w->bar=(x-230)/31;
            else if (x<210) parts_grid(m,0);
            return 1;
        }
        if (y>=65 && y<110 && x>=230 && x<726 && (x-230)/31<m->song.row[m->song.pos].bars) {
            w->bar=(x-230)/31; return 1;
        }
        return 0;
    }
    if (edge && m->song.mode && m->song.length && y>=437 && y<465 && x>=24 && x<174) {
        w->bar=0;
        parts_open(m);
        return 1;
    }
    if (w->page==DRAW_VIEW) {
        if (edge) {
            w->old=16; w->drag=0;
            if (x>=24 && x<829 && y>=73 && y<124) { w->lane=(x-24)/115; return 1; }
            if (x<27 || x>=827 || y<137 || y>413) return 0;
        } else if (w->old==16) return 0;
        int i=bound(((int)x-27)/50,0,15);
        if (w->fine) {
            if (edge) {
                m->cursor=w->old=i;
                w->anchor=pen_read(m,i); w->anchor_y=y;
                return 1;
            }
            unsigned value=bound(w->anchor+((int)w->anchor_y-(int)y)/6,0,pen_max[w->lane]);
            if (value==pen_read(m,w->old)) return 0;
            pen_write(m,w->old,value);
            return 1;
        }
        unsigned n=(bound(389-(int)y,0,242)*pen_max[w->lane]+121)/242;
        if (!edge && i==w->old && n==w->previous) return 0;
        if (w->old!=16 && i!=w->old) {
            int dir=i>w->old?1:-1;
            for (int j=w->old+dir;j!=i;j+=dir)
                pen_write(m,j,w->previous+((int)n-w->previous)*(j-w->old)/(i-w->old));
        }
        m->cursor=w->old=i; w->previous=n;
        pen_write(m,i,n);
        return 1;
    }
    if (!w->page && m->song.mode && !m->song.ended && m->song.length && edge && y>=117 && y<413) {
        if (x>=24 && x<403) {
            unsigned r=(m->song.pos&~7u)+(y-117)/37;
            if (r>=m->song.length) return 0;
            song_select(m,r);
        } else if (x<427) return 0;
        else if (m->song.row[m->song.pos].scene && x>=451 && x<829 && y>=232 && y<368) {
            unsigned t=(x-451)/96+4*((y-232)/74);
            if ((x-451)%96>=90 || (y-232)%74>=62) return 0;
            m->track=t; w->bar=0; parts_open(m); parts_grid(m,0);
            return 1;
        }
        w->bar=0; parts_open(m); return 1;
    }
    return 0;
}
#undef FK
