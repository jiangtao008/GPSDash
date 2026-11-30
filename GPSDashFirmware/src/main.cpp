#include <Arduino.h>
#include <lvgl.h>
#include <math.h>
#include <algorithm>
#include <stdio.h>
#include <string.h>
// Board wiring from the requirements document. Change these only in this section.
static constexpr int PIN_KEY1=13, PIN_KEY2=5, PIN_GPS_RX=16, PIN_GPS_TX=17;
static constexpr uint32_t GPS_BAUD = 9600;
static constexpr uint16_t W=240, H=320;
static constexpr uint16_t C_BG=0x0861, C_PANEL=0x10A3, C_PANEL_LIGHT=0x1946, C_CYAN=0x3DDF, C_GREEN=0x07E0, C_YELLOW=0xFFE0, C_RED=0xF800, C_WHITE=0xFFFF, C_GRAY=0x9CF3;
HardwareSerial GpsSerial(1);
#include "display_driver.h"
enum Page:uint8_t {
    INIT,MAIN,SATELLITES,SKY,RAW
};
enum Filter:uint8_t {
    ALL,GPS,BDS
};
struct Sat {
    uint16_t id,az;
    uint8_t el,snr;
    bool valid,inUse;
};
static Sat sats[40];
static uint8_t satCount=0,used=0,inView=0,quality=0,mode=0;
static float hdop=NAN,vdop=NAN,pdop=NAN,alt=NAN,speed=0,course=NAN,maxSpeed=0;
static double lat=NAN,lon=NAN,distanceKm=0,speedSum=0;
static uint32_t speedN=0,rxBytes=0,nmeaCount=0,errCount=0,startMs=0,firstFixMs=0,lastGpsMs=0,lastSatelliteUpdateMs=0,lastStatsMs=0;
static constexpr uint32_t GPS_DATA_TIMEOUT_MS = 5000;
static constexpr uint32_t SATELLITE_DATA_TIMEOUT_MS = 15000;
static bool fix=false,curvePaused=false,unitMph=false,rawPaused=false;
static uint16_t year=0;
static uint8_t month=0,day=0,hh=0,mm=0,ss=0;
static float speedHist[48],altHist[48];
static uint8_t histAt=0,histN=0;
static char sentence[160];
static uint8_t sentenceLen=0;
static char rawLines[17][80];
static uint8_t rawAt=0;
static Page page=INIT;
static Filter filter=ALL;
static uint8_t rawFilter=0;
static char uiBuf[1800];
static lv_obj_t *root=nullptr,*title=nullptr,*body=nullptr,*hint=nullptr,*chartSpeed=nullptr,*chartAlt=nullptr,*speedStats=nullptr,*maxSpeedLabel=nullptr,*avgSpeedLabel=nullptr,*distanceLabel=nullptr,*altitudeLabel=nullptr,*coordsLabel=nullptr,*longitudeLabel=nullptr,*unitLabel=nullptr,*statusLabel=nullptr,*timeLabel=nullptr,*key1StatusLabel=nullptr;
static lv_obj_t *satBars[22]= {
}
,*satLabels[22]= {
}
,*satVisibleDots[22]= {
}
,*skyDots[40]= {
};
static uint32_t lastUiMs=0;
static uint32_t lastLvglTickMs=0;
static lv_color_t color565(uint16_t value) {
    lv_color_t color;
    color.full = value;
    return color;
}

static const char* pageName(Page p) {
    switch(p) {
        case INIT:return "INITIALIZE";
        case MAIN:return "GPS DASHBOARD";
        case SATELLITES:return "SATELLITES";
        case SKY:return "SKY PLOT";
        default:return "RAW DATA";
    }
}
static void drawPage();
static void setPage(Page p) {
    page=p;
    drawPage();
}
static void updateChart(lv_obj_t* chart,float *values,uint8_t count,uint8_t at,bool altitude) {
    if(!chart)return;
    lv_chart_series_t*s=lv_chart_get_series_next(chart,nullptr);
    if(!s)return;
    for(uint8_t i=0;i<48;i++) {
        uint8_t idx=(at+i)%48;
        lv_chart_set_value_by_id(chart,s,i,(i<count&&isfinite(values[idx]))?(lv_coord_t)values[idx]:LV_CHART_POINT_NONE);
    }
    lv_chart_refresh(chart);
}
static lv_obj_t* label(lv_obj_t*p,int x,int y,const char*t,const lv_font_t*f,lv_color_t c) {
    lv_obj_t*o=lv_label_create(p);
    lv_label_set_text(o,t);
    lv_obj_set_pos(o,x,y);
    lv_obj_set_style_text_font(o,f,0);
    lv_obj_set_style_text_color(o,c,0);
    return o;
}
static lv_obj_t* chartMake(lv_obj_t*p,int x,int y,int w,int h,lv_color_t c) {
    lv_obj_t*o=lv_chart_create(p);
    lv_obj_set_pos(o,x,y);
    lv_obj_set_size(o,w,h);
    lv_chart_set_type(o,LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(o,48);
    lv_chart_set_div_line_count(o,0,0);
    lv_obj_set_style_bg_color(o,color565(C_BG),0);
    lv_obj_set_style_border_width(o,0,0);
    lv_obj_set_style_line_width(o,1,LV_PART_ITEMS);
    lv_obj_set_style_size(o,0,LV_PART_INDICATOR);
    lv_chart_add_series(o,c,LV_CHART_AXIS_PRIMARY_Y);
    return o;
}
static lv_obj_t* panel(lv_obj_t *parent, int x, int y, int width, int height, uint16_t fill=C_PANEL) {
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_radius(object, 9, 0);
    lv_obj_set_style_bg_color(object, color565(fill), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(object, color565(C_PANEL_LIGHT), 0);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_pad_all(object, 0, 0);
    return object;
}

static void divider(lv_obj_t *parent, int x, int y, int width, uint16_t color=C_PANEL_LIGHT) {
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_set_pos(line, x, y);
    lv_obj_set_size(line, width, 1);
    lv_obj_set_style_bg_color(line, color565(color), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_radius(line, 0, 0);
}

static void base(const char *section, const char *prompt) {
    root = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(root, color565(C_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    title = label(root, 10, 6, "GPS / FIELD UNIT", &lv_font_montserrat_14, color565(C_WHITE));
    lv_obj_t *statusPill = panel(root, 164, 5, 66, 22, C_PANEL_LIGHT);
    lv_obj_set_style_radius(statusPill, 11, 0);
    statusLabel = label(root, 171, 10, "NO FIX", &lv_font_montserrat_10, color565(C_YELLOW));
    label(root, 10, 25, section, &lv_font_montserrat_10, color565(C_CYAN));
    timeLabel = label(root, 170, 25, "--:--:--", &lv_font_montserrat_10, color565(C_GRAY));
    lv_obj_set_width(timeLabel, 60);
    lv_label_set_long_mode(timeLabel, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(timeLabel, LV_TEXT_ALIGN_RIGHT, 0);
    divider(root, 10, 43, 220, C_PANEL_LIGHT);

    hint = label(root, 9, 305, prompt, &lv_font_montserrat_10, color565(C_GRAY));
}

static void drawPage() {
    lv_obj_t *oldScreen = lv_scr_act();
    chartSpeed = chartAlt = nullptr;
    speedStats = maxSpeedLabel = avgSpeedLabel = distanceLabel = altitudeLabel = coordsLabel = longitudeLabel = unitLabel = nullptr;
    statusLabel = timeLabel = key1StatusLabel = nullptr;
    for (auto &object : satBars) object = nullptr;
    for (auto &object : satLabels) object = nullptr;
    for (auto &object : satVisibleDots) object = nullptr;
    for (auto &object : skyDots) object = nullptr;

    if (page == INIT) {
        base("STARTUP / GNSS ACQUISITION", "K1  ENTER DASHBOARD");
        panel(root, 12, 54, 216, 235);
        label(root, 24, 67, "SYSTEM CHECK", &lv_font_montserrat_12, color565(C_CYAN));
        divider(root, 24, 88, 192);
        body = label(root, 26, 99,
                     "DISPLAY       READY\n\nGPS UART      READY\n\nNMEA STREAM   WAITING\n\nSATELLITES    SEARCHING\n\nFIRST FIX     WAITING",
                     &lv_font_montserrat_12, color565(C_WHITE));
        lv_obj_t *progressTrack = panel(root, 26, 243, 188, 8, C_PANEL_LIGHT);
        lv_obj_set_style_radius(progressTrack, 4, 0);
        lv_obj_t *progress = lv_bar_create(root);
        lv_obj_set_pos(progress, 26, 243);
        lv_obj_set_size(progress, 188, 8);
        lv_bar_set_range(progress, 0, 100);
        lv_bar_set_value(progress, fix ? 100 : (nmeaCount ? 55 : 18), LV_ANIM_OFF);
        lv_obj_set_style_radius(progress, 4, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(progress, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_bg_color(progress, color565(C_CYAN), LV_PART_INDICATOR);
        label(root, 26, 261, "POWER ON  /  WAITING FOR POSITION", &lv_font_montserrat_10,
              color565(C_GRAY));
        key1StatusLabel = label(root, 26, 276, "KEY1 GPIO13: READY", &lv_font_montserrat_10,
                                color565(C_CYAN));
    }
    else if (page == MAIN) {
        base("LIVE NAVIGATION", "K1 NEXT   K2 CURVES   K2x2 RESET");

        panel(root, 10, 49, 220, 67, C_PANEL);
        label(root, 20, 55, "CURRENT SPEED", &lv_font_montserrat_10, color565(C_GRAY));
        body = label(root, 18, 67, "--.-", &lv_font_montserrat_28, color565(C_CYAN));
        unitLabel = label(root, 143, 84, unitMph ? "MPH" : "KM/H",
                          &lv_font_montserrat_12, color565(C_CYAN));

        panel(root, 10, 122, 106, 39, C_PANEL_LIGHT);
        panel(root, 124, 122, 106, 39, C_PANEL_LIGHT);
        label(root, 19, 126, "MAX SPEED", &lv_font_montserrat_10, color565(C_GRAY));
        label(root, 133, 126, "AVG SPEED", &lv_font_montserrat_10, color565(C_GRAY));
        maxSpeedLabel = label(root, 19, 140, "--.-", &lv_font_montserrat_12, color565(C_WHITE));
        avgSpeedLabel = label(root, 133, 140, "--.-", &lv_font_montserrat_12, color565(C_WHITE));

        panel(root, 10, 167, 220, 39, C_PANEL);
        label(root, 18, 169, "SPEED TREND", &lv_font_montserrat_10, color565(C_CYAN));
        chartSpeed = chartMake(root, 17, 181, 206, 22, color565(C_CYAN));

        panel(root, 10, 211, 220, 39, C_PANEL);
        label(root, 18, 213, "ALTITUDE PROFILE", &lv_font_montserrat_10, color565(C_YELLOW));
        chartAlt = chartMake(root, 17, 225, 206, 22, color565(C_YELLOW));

        panel(root, 10, 255, 220, 45, C_PANEL_LIGHT);
        label(root, 18, 259, "TRIP", &lv_font_montserrat_10, color565(C_GRAY));
        label(root, 81, 259, "ALTITUDE", &lv_font_montserrat_10, color565(C_GRAY));
        distanceLabel = label(root, 18, 273, "--.-- km", &lv_font_montserrat_12, color565(C_WHITE));
        altitudeLabel = label(root, 81, 273, "--.- m", &lv_font_montserrat_12, color565(C_WHITE));
        coordsLabel = label(root, 143, 260, "LAT --", &lv_font_montserrat_10, color565(C_WHITE));
        longitudeLabel = label(root, 143, 276, "LON --", &lv_font_montserrat_10, color565(C_WHITE));
    }
    else if (page == SATELLITES) {
        base("SIGNAL / FIX QUALITY", "K1 NEXT   K2 GPS / BDS / ALL");
        panel(root, 10, 50, 220, 56, C_PANEL);
        body = label(root, 20, 57, "FIX  --       MODE  --\nUSED  --       VIEW  --\nHDOP --       PDOP --",
                     &lv_font_montserrat_12, color565(C_WHITE));

        label(root, 28, 114, "PRN / C/N0", &lv_font_montserrat_10, color565(C_GRAY));
        label(root, 137, 114, "PRN / C/N0", &lv_font_montserrat_10, color565(C_GRAY));
        divider(root, 14, 129, 212);
    }
    else if (page == SKY) {
        base("SATELLITE SKY VIEW", "K1 NEXT   K2 CONSTELLATION");
        panel(root, 16, 50, 208, 238, C_PANEL);

        // Elevation rings: horizon, 45 degrees, and zenith.
        const int ringX[] = {32, 62, 92};
        const int ringY[] = {67, 97, 127};
        const int ringSize[] = {176, 116, 56};
        for (uint8_t i = 0; i < 3; ++i) {
            lv_obj_t *ring = lv_obj_create(root);
            lv_obj_set_pos(ring, ringX[i], ringY[i]);
            lv_obj_set_size(ring, ringSize[i], ringSize[i]);
            lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(ring, color565(i == 0 ? C_GRAY : C_PANEL_LIGHT), 0);
            lv_obj_set_style_border_width(ring, 1, 0);
        }

        lv_obj_t *northSouth = lv_obj_create(root);
        lv_obj_set_pos(northSouth, 119, 69);
        lv_obj_set_size(northSouth, 1, 172);
        lv_obj_set_style_bg_color(northSouth, color565(C_PANEL_LIGHT), 0);
        lv_obj_set_style_border_width(northSouth, 0, 0);
        lv_obj_t *eastWest = lv_obj_create(root);
        lv_obj_set_pos(eastWest, 34, 154);
        lv_obj_set_size(eastWest, 172, 1);
        lv_obj_set_style_bg_color(eastWest, color565(C_PANEL_LIGHT), 0);
        lv_obj_set_style_border_width(eastWest, 0, 0);

        label(root, 114, 53, "N", &lv_font_montserrat_10, color565(C_WHITE));
        label(root, 214, 151, "E", &lv_font_montserrat_10, color565(C_WHITE));
        label(root, 114, 244, "S", &lv_font_montserrat_10, color565(C_WHITE));
        label(root, 10, 151, "W", &lv_font_montserrat_10, color565(C_WHITE));
        body = label(root, 24, 265, "VISIBLE 00     USED 00     ALL",
                     &lv_font_montserrat_10, color565(C_CYAN));
    }
    else {
        base("NMEA / UART MONITOR", "K1 NEXT   K2 PAUSE   K2x2 FILTER");
        panel(root, 10, 50, 220, 239, C_PANEL);
        body = label(root, 18, 59, "RX 0     NMEA 0     ERR 0\nFILTER: ALL\n--------------------------",
                     &lv_font_montserrat_10, color565(C_CYAN));
    }

    lv_scr_load(root);
    if (oldScreen && oldScreen != root) lv_obj_del_async(oldScreen);
}
static double nmeaCoord(const char*v,const char*hem) {
    if(!v||!*v)return NAN;
    double x=atof(v),deg=floor(x/100.0),mins=x-deg*100.0;
    double d=deg+mins/60.0;
    if(hem&&(*hem=='S'||*hem=='W'))d=-d;
    return d;
}
static bool parseUtcTime(const char *value, uint8_t &hours, uint8_t &minutes, uint8_t &seconds) {
    if (!value || strlen(value) < 6) return false;
    for (uint8_t i = 0; i < 6; ++i) {
        if (value[i] < '0' || value[i] > '9') return false;
    }
    const uint8_t parsedHours = (value[0] - '0') * 10 + (value[1] - '0');
    const uint8_t parsedMinutes = (value[2] - '0') * 10 + (value[3] - '0');
    const uint8_t parsedSeconds = (value[4] - '0') * 10 + (value[5] - '0');
    if (parsedHours > 23 || parsedMinutes > 59 || parsedSeconds > 60) return false;
    hours = parsedHours;
    minutes = parsedMinutes;
    seconds = parsedSeconds;
    return true;
}
static int split(char*s,char*parts[],int cap) {
    int n=0;
    if(cap)parts[n++]=s;
    for(char*p=s;*p&&n<cap;p++)if(*p==',') {
        *p=0;
        parts[n++]=p+1;
    }
    return n;
}
static Sat* getSat(uint16_t id) {
    for(uint8_t i=0;i<satCount;i++)if(sats[i].id==id)return &sats[i];
    if(satCount<40) {
        Sat*s=&sats[satCount++];
        *s = {
            id, 0, 0, 0, false, false
        };
        return s;
    }
    return nullptr;
}
static void parseSentence(char*line) {
    if(line[0]!='$')return;
    char*star=strchr(line,'*');
    if(!star) {
        errCount++;
        return;
    }
    uint8_t check=0;
    for(char*p=line+1;p<star;p++)check^=(uint8_t)*p;
    char*end=nullptr;
    long expected=strtol(star+1,&end,16);
    if(end==star+1||check!=(uint8_t)expected) {
        errCount++;
        return;
    }
    *star=0;
    char*field[40];
    int n=split(line,field,40);
    if(!n)return;
    const char*type=field[0]+(strlen(field[0])>=3?strlen(field[0])-3:0);
    nmeaCount++;
    lastGpsMs=millis();
    if(!strcmp(type,"GGA")&&n>9) {
        lat=nmeaCoord(field[2],field[3]);
        lon=nmeaCoord(field[4],field[5]);
        quality=atoi(field[6]);
        used=atoi(field[7]);
        hdop=atof(field[8]);
        alt=atof(field[9]);
        fix=quality>0;
    }
    else if(!strcmp(type,"RMC")&&n>9) {
        parseUtcTime(field[1], hh, mm, ss);
        fix=field[2][0]=='A';
        lat=nmeaCoord(field[3],field[4]);
        lon=nmeaCoord(field[5],field[6]);
        float knots=atof(field[7]);
        speed=knots*1.852f;
        course=atof(field[8]);
        if(strlen(field[9])>=6) {
            day=atoi(field[9]);
            month=atoi(field[9]+2);
            year=2000+atoi(field[9]+4);
        }
        if(firstFixMs==0&&fix)firstFixMs=millis()-startMs;
    }
    else if(!strcmp(type,"GSA")&&n>=18) {
        mode=atoi(field[2]);
        pdop=atof(field[n-3]);
        hdop=atof(field[n-2]);
        vdop=atof(field[n-1]);
        for(uint8_t i=0;i<satCount;i++)sats[i].inUse=false;
        for(int i=3;i<15&&i<n-3;i++)if(atoi(field[i])) {
            Sat*s=getSat(atoi(field[i]));
            if(s)s->inUse=true;
        }
    }
    else if(!strcmp(type,"GSV")&&n>=4) {
        lastSatelliteUpdateMs = millis();
        inView=atoi(field[3]);
        for(int i=4;i+3<n;i+=4) {
            uint16_t id=atoi(field[i]);
            if(!id)continue;
            Sat*s=getSat(id);
            if(!s)continue;
            s->el=constrain(atoi(field[i+1]),0,90);
            s->az=constrain(atoi(field[i+2]),0,359);
            s->snr=constrain(atoi(field[i+3]),0,99);
            s->valid=true;
        }
    }
    else if(!strcmp(type,"VTG")&&n>7) {
        course=atof(field[1]);
        speed=atof(field[7]);
    }
    else if(!strcmp(type,"ZDA")&&n>4) {
        parseUtcTime(field[1], hh, mm, ss);
        day=atoi(field[2]);
        month=atoi(field[3]);
        year=atoi(field[4]);
    }
}
static void gpsPump() {
    while(GpsSerial.available()) {
        char c=GpsSerial.read();
        rxBytes++;
        if(c=='$') {
            sentenceLen=0;
            sentence[sentenceLen++]=c;
        }
        else if(sentenceLen) {
            if(c=='\n') {
                sentence[sentenceLen]=0;
                while(sentenceLen&&(sentence[sentenceLen-1]=='\r'||sentence[sentenceLen-1]=='\n'))sentence[--sentenceLen]=0;
                strncpy(rawLines[rawAt],sentence,sizeof(rawLines[0])-1);
                rawLines[rawAt][sizeof(rawLines[0])-1]=0;
                rawAt=(rawAt+1)%17;
                parseSentence(sentence);
                sentenceLen=0;
            }
            else if(sentenceLen<sizeof(sentence)-1)sentence[sentenceLen++]=c;
            else sentenceLen=0;
        }
    }
}
struct Key {
    uint8_t pin;
    bool activeHigh;
    bool stablePressed;
    bool rawPressed;
    bool longSent;
    bool clickPending;
    uint32_t edge;
    uint32_t pressedAt;
    uint32_t clickAt;
};

static Key k1 {PIN_KEY1, true, false, false, false, false, 0, 0, 0};
static Key k2 {PIN_KEY2, false, false, false, false, false, 0, 0, 0};
enum Ev {
    EV_NONE,EV_SHORT,EV_LONG,EV_DOUBLE
};
static Ev updateKey(Key &key, uint32_t now, bool supportsDoubleClick) {
    const bool pressed = digitalRead(key.pin) == (key.activeHigh ? HIGH : LOW);

    if (pressed != key.rawPressed) {
        key.rawPressed = pressed;
        key.edge = now;
    }

    if (now - key.edge >= 30 && pressed != key.stablePressed) {
        key.stablePressed = pressed;

        if (pressed) {
            key.pressedAt = now;
            key.longSent = false;
        } else if (!key.longSent) {
            if (!supportsDoubleClick) return EV_SHORT;
            if (key.clickPending && now - key.clickAt < 300) {
                key.clickPending = false;
                return EV_DOUBLE;
            }
            key.clickPending = true;
            key.clickAt = now;
        }
    }

    // Do not turn a release near the long-press threshold into a long press
    // while its release edge is still being debounced.
    if (pressed && key.stablePressed && !key.longSent && now - key.pressedAt >= 1000) {
        key.longSent = true;
        key.clickPending = false;
        return EV_LONG;
    }

    if (key.clickPending && now - key.clickAt >= 300) {
        key.clickPending = false;
        return EV_SHORT;
    }

    return EV_NONE;
}
static void resetStats() {
    maxSpeed=0;
    speedSum=0;
    speedN=0;
    distanceKm=0;
    histAt=histN=0;
}
static void handleKeys() {
    uint32_t now=millis();
    Ev a = updateKey(k1, now, false);
    Ev b = updateKey(k2, now, true);

    // On the startup screen, leave as soon as the active-high KEY1 press is
    // debounced. Consume its release so it does not also advance another page.
    if (page == INIT && k1.stablePressed) {
        k1.longSent = true;
        Serial.println("[button] KEY1 GPIO13 pressed; opening MAIN");
        setPage(MAIN);
        return;
    }

    const Page pageAtKeyEvent = page;
    if(a==EV_SHORT||a==EV_DOUBLE) {
        if(pageAtKeyEvent==INIT)setPage(MAIN);
        else if(pageAtKeyEvent==MAIN)setPage(SATELLITES);
        else if(pageAtKeyEvent==SATELLITES)setPage(SKY);
        else if(pageAtKeyEvent==SKY)setPage(RAW);
        else setPage(MAIN);
    } else if(a==EV_LONG) {
        if(pageAtKeyEvent==INIT)setPage(MAIN);
        else if(pageAtKeyEvent==MAIN)setPage(RAW);
        else if(pageAtKeyEvent==SATELLITES)setPage(MAIN);
        else if(pageAtKeyEvent==SKY)setPage(SATELLITES);
        else if(pageAtKeyEvent==RAW)setPage(SKY);
    }
    if(b==EV_SHORT) {
        if(page==MAIN)curvePaused=!curvePaused;
        else if(page==SATELLITES||page==SKY)filter=(Filter)((filter+1)%3);
        else if(page==RAW)rawPaused=!rawPaused;
    }
    if(b==EV_DOUBLE) {
        if(page==MAIN)resetStats();
        else if(page==RAW)rawFilter=(rawFilter+1)%5;
    }
    if(b==EV_LONG) {
        if(page==MAIN)unitMph=!unitMph;
        else if(page==RAW)for(auto &line:rawLines)line[0]=0;
    }
}
static void expireLiveData() {
    const uint32_t now = millis();

    if (lastGpsMs != 0 && now - lastGpsMs > GPS_DATA_TIMEOUT_MS) {
        fix = false;
        quality = 0;
        mode = 0;
        used = 0;
        inView = 0;
        speed = 0;
        alt = NAN;
        hdop = NAN;
        vdop = NAN;
        pdop = NAN;
        satCount = 0;
        for (Sat &satellite : sats) {
            satellite.valid = false;
            satellite.inUse = false;
        }
        lastGpsMs = 0;
        lastSatelliteUpdateMs = 0;
    }

    if (lastSatelliteUpdateMs != 0 &&
        now - lastSatelliteUpdateMs > SATELLITE_DATA_TIMEOUT_MS) {
        satCount = 0;
        inView = 0;
        for (Sat &satellite : sats) {
            satellite.valid = false;
            satellite.inUse = false;
        }
        lastSatelliteUpdateMs = 0;
    }
}

static void statsTick() {
    uint32_t now=millis();
    if(now-lastStatsMs<1000)return;
    float dt=(now-lastStatsMs)/1000.f;
    lastStatsMs=now;
    if(!fix||now-lastGpsMs>2500) {
        fix=false;
        return;
    }
    if(speed>maxSpeed)maxSpeed=speed;
    speedSum+=speed;
    speedN++;
    static double oldLat=NAN,oldLon=NAN;
    if(isfinite(lat)&&isfinite(lon)) {
        if(isfinite(oldLat)) {
            double r=6371.0, p1=oldLat*PI/180,p2=lat*PI/180,dp=p2-p1,dl=(lon-oldLon)*PI/180;
            double a=sin(dp/2)*sin(dp/2)+cos(p1)*cos(p2)*sin(dl/2)*sin(dl/2);
            double d=2*r*atan2(sqrt(a),sqrt(1-a));
            if(d<0.1)distanceKm+=d;
        }
        oldLat=lat;
        oldLon=lon;
    }
    if(!curvePaused) {
        speedHist[histAt]=speed;
        altHist[histAt]=alt;
        histAt=(histAt+1)%48;
        if(histN<48)histN++;
    }
    (void)dt;
}
static void updateUI() {
    uint32_t now=millis();
    if(now-lastUiMs<250)return;
    lastUiMs=now;
    char buf[1200];
    if(page==INIT&&root) {
        char elapsed[20];
        snprintf(elapsed,sizeof(elapsed),"%02lu:%02lu:%02lu",(now-startMs)/3600000,(now-startMs)/60000%60,(now-startMs)/1000%60);
        snprintf(buf, sizeof(buf),
                 "DISPLAY       READY\n\nGPS UART      READY\n\nNMEA STREAM   %s\n\nSATELLITES    %02u / SEARCH\n\nFIRST FIX     %s\n\nUPTIME  %s",
                 nmeaCount ? "ACTIVE" : "WAITING", inView,
                 fix ? "LOCKED" : "WAITING", elapsed);
        lv_label_set_text(body,buf);
        if (fix || nmeaCount > 0) setPage(MAIN);
    }
    if (statusLabel) {
        lv_label_set_text(statusLabel, fix ? "FIX" : "NO FIX");
        lv_obj_set_style_text_color(statusLabel, color565(fix ? C_GREEN : C_YELLOW), 0);
    }
    if (timeLabel) {
        const unsigned beijingHour = ((unsigned)hh + 8) % 24;
        lv_label_set_text_fmt(timeLabel, "%02u:%02u:%02u",
                              beijingHour, (unsigned)mm, (unsigned)ss);
    }
    if (page == INIT && key1StatusLabel) {
        lv_label_set_text(key1StatusLabel,
                          digitalRead(PIN_KEY1) == HIGH ? "KEY1 GPIO13: PRESSED" : "KEY1 GPIO13: READY");
    }
    if(page==MAIN&&body) {
        double sp=unitMph?speed*0.621371:speed;
        if (fix && isfinite(sp)) lv_label_set_text_fmt(body, "%5.1f", sp);
        else lv_label_set_text(body, "--.-");
        if (unitLabel) lv_label_set_text(unitLabel, unitMph ? "MPH" : "KM/H");
        if (maxSpeedLabel) {
            lv_label_set_text_fmt(maxSpeedLabel, "%5.1f", unitMph ? maxSpeed * 0.621371 : maxSpeed);
        }
        if (avgSpeedLabel) {
            const float average = speedN ? speedSum / speedN : 0;
            lv_label_set_text_fmt(avgSpeedLabel, "%5.1f", unitMph ? average * 0.621371 : average);
        }
        if (distanceLabel) {
            lv_label_set_text_fmt(distanceLabel, "%.2f km", distanceKm);
        }
        if (altitudeLabel) {
            if (fix && isfinite(alt)) lv_label_set_text_fmt(altitudeLabel, "%.1f m", alt);
            else lv_label_set_text(altitudeLabel, "--.- m");
        }
        if (coordsLabel) {
            if (fix && isfinite(lat)) lv_label_set_text_fmt(coordsLabel, "LAT %.2f", lat);
            else lv_label_set_text(coordsLabel, "LAT --");
        }
        if (longitudeLabel) {
            if (fix && isfinite(lon)) lv_label_set_text_fmt(longitudeLabel, "LON %.2f", lon);
            else lv_label_set_text(longitudeLabel, "LON --");
        }
        updateChart(chartSpeed,speedHist,histN,histAt,false);
        updateChart(chartAlt,altHist,histN,histAt,true);
    }
    if(page==SATELLITES&&body) {
        snprintf(buf, sizeof(buf), "FIX  %s       MODE  %s\nUSED %02u       VIEW  %02u\nHDOP %s%.1f     PDOP %s%.1f",
                 fix ? "LOCK" : "----", mode == 3 ? "3D" : mode == 2 ? "2D" : "--",
                 used, inView, isfinite(hdop) ? "" : "--", isfinite(hdop) ? hdop : 0,
                 isfinite(pdop) ? "" : "--", isfinite(pdop) ? pdop : 0);
        lv_label_set_text(body,buf);
        for(uint8_t i=0;i<22;i++) {
            if(!satBars[i]) {
                const int column = i / 11;
                const int row = i % 11;
                const int x = column == 0 ? 14 : 124;
                int y = 135 + row * 15;
                satVisibleDots[i] = lv_obj_create(root);
                lv_obj_set_size(satVisibleDots[i], 7, 7);
                lv_obj_set_pos(satVisibleDots[i], x, y + 4);
                lv_obj_set_style_radius(satVisibleDots[i], LV_RADIUS_CIRCLE, 0);
                lv_obj_set_style_bg_opa(satVisibleDots[i], LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(satVisibleDots[i], 0, 0);
                satBars[i] = lv_bar_create(root);
                lv_obj_set_size(satBars[i], 50, 7);
                lv_obj_set_pos(satBars[i], x + 45, y + 4);
                lv_bar_set_range(satBars[i], 0, 60);
                lv_obj_set_style_radius(satBars[i], 4, LV_PART_MAIN);
                lv_obj_set_style_radius(satBars[i], 4, LV_PART_INDICATOR);
                lv_obj_set_style_bg_color(satBars[i], color565(C_PANEL_LIGHT), LV_PART_MAIN);
                satLabels[i] = label(root, x + 10, y, "", &lv_font_montserrat_10, color565(C_WHITE));
            }
            if(i<satCount&&sats[i].valid) {
                Sat&s=sats[i];
                lv_bar_set_value(satBars[i],s.snr,LV_ANIM_OFF);
                lv_obj_set_style_bg_color(satBars[i],color565(s.inUse?C_GREEN:C_YELLOW),LV_PART_INDICATOR);
                lv_obj_set_style_bg_color(satVisibleDots[i], color565(C_GREEN), 0);
                lv_label_set_text_fmt(satLabels[i], "%03u", s.id);
            }
            else {
                lv_bar_set_value(satBars[i],0,LV_ANIM_OFF);
                lv_obj_set_style_bg_color(satVisibleDots[i], color565(C_GRAY), 0);
                lv_label_set_text(satLabels[i],"---");
            }
        }
    }
    if(page==SKY&&body) {
        snprintf(buf, sizeof(buf), "VISIBLE %02u     USED %02u     %s", inView, used,
                 filter == GPS ? "GPS" : filter == BDS ? "BDS" : "ALL");
        lv_label_set_text(body,buf);
        for(uint8_t i=0;i<40;i++) {
            if(!skyDots[i]) {
                skyDots[i]=lv_obj_create(root);
                lv_obj_set_size(skyDots[i],10,10);
                lv_obj_set_style_radius(skyDots[i],LV_RADIUS_CIRCLE,0);
                lv_obj_set_style_border_width(skyDots[i],0,0);
            }
            if(i<satCount&&sats[i].valid) {
                Sat&s=sats[i];
                float rad=(90-s.el)*0.84f*PI/180.0f;
                int x=120+(int)(76*sin(s.az*PI/180)*sin(rad)),y=155-(int)(76*cos(s.az*PI/180)*sin(rad));
                lv_obj_clear_flag(skyDots[i],LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_pos(skyDots[i],x-5,y-5);
                lv_obj_set_style_bg_color(skyDots[i],color565(s.inUse?C_GREEN:C_YELLOW),0);
            }
            else lv_obj_add_flag(skyDots[i],LV_OBJ_FLAG_HIDDEN);
        }
    }
    if(page==RAW&&body) {
        static char frozenRaw[1200];
        if(!rawPaused) {
            const char*names[]= {
                "ALL","GGA","RMC","GSA","GSV"
            };
            int pos=snprintf(buf,sizeof(buf),"RX %lu  NMEA %lu  ERR %lu\nFILTER: %s%s\n--------------------------\n",(unsigned long)rxBytes,(unsigned long)nmeaCount,(unsigned long)errCount,names[rawFilter],rawPaused?" [PAUSED]":"");
            for(uint8_t i=0;i<17;i++) {
                uint8_t idx=(rawAt+i)%17;
                char*line=rawLines[idx];
                bool match=rawFilter==0||(rawFilter==1&&strstr(line,"GGA"))||(rawFilter==2&&strstr(line,"RMC"))||(rawFilter==3&&strstr(line,"GSA"))||(rawFilter==4&&strstr(line,"GSV"));
                if(line[0]&&match&&pos<(int)sizeof(buf)-90)pos+=snprintf(buf+pos,sizeof(buf)-pos,"%.34s\n",line);
            }
            strncpy(frozenRaw,buf,sizeof(frozenRaw)-1);
            frozenRaw[sizeof(frozenRaw)-1]=0;
        }
        lv_label_set_text(body,rawPaused?frozenRaw:buf);
    }
}
void setup() {
    startMs=millis();
    Serial.begin(115200);
    pinMode(PIN_KEY1, INPUT_PULLDOWN);
    pinMode(PIN_KEY2, INPUT_PULLUP);
    displayBegin();
    lv_init();
    lastLvglTickMs = millis();
    static lv_color_t buf1[240*32];
    static lv_color_t buf2[240*32];
    static lv_disp_draw_buf_t draw;
    lv_disp_draw_buf_init(&draw,buf1,buf2,240*32);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res=W;
    drv.ver_res=H;
    drv.flush_cb=displayFlush;
    drv.draw_buf=&draw;
    lv_disp_drv_register(&drv);
    GpsSerial.begin(GPS_BAUD,SERIAL_8N1,PIN_GPS_RX,PIN_GPS_TX);
    lastStatsMs=millis();
    setPage(INIT);
}
void loop() {
    gpsPump();
    expireLiveData();
    handleKeys();
    statsTick();
    updateUI();

    const uint32_t now = millis();
    lv_tick_inc(now - lastLvglTickMs);
    lastLvglTickMs = now;
    lv_timer_handler();
    delay(5);
}
