/* motore.c - Meteo: previsioni da open-meteo.com. Gira dentro il browser ("nsfb --app meteo ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY USCITA CITTA'
 * PROXY "-" = diretti. Fuori va solo il nome della citta' scelta (e poi le sue coordinate). Righe: OK | citta | paese |
 * T temp percepita umidita vento codice giorno | D data codice massima minima pioggia% (temperature e vento per 10);
 * oppure "ERR motivo". GPL v2, come NetSurf. */
#include "rete.h"

static int meteo_main(const char *proxy, const char *out, const char *city)
{
	static char url[1024], name[128], country[128], region[128], tmp[600];
	const char *p, *cur, *day, *t;
	char *q, lat[32], lon[32];
	CURL *c;
	FILE *f;
	int i;

	curl_global_init(CURL_GLOBAL_DEFAULT);
	c = curl_easy_init();
	if (c == NULL)
		return mt_fail(out, "Errore interno");
	curl_easy_setopt(c, CURLOPT_PROXY, strcmp(proxy, "-") ? proxy : "");
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, mt_data);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 25L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	if (getenv("METEO_CA")) /* solo per le prove dal PC: sull'iPad vale /browser/res/ca-bundle */
		curl_easy_setopt(c, CURLOPT_CAINFO, getenv("METEO_CA"));

	q = curl_easy_escape(c, city, 0);
	snprintf(url, sizeof url, "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=it&format=json", q);
	curl_free(q);
	if (mt_get(c, url))
		return mt_fail(out, "Non riesco a collegarmi");
	p = strstr(mt_buf, "\"results\":");
	t = mt_key(p, "latitude");
	if (t == NULL)
		return mt_fail(out, "Città non trovata");
	snprintf(lat, sizeof lat, "%.4f", atof(t));
	t = mt_key(p, "longitude");
	snprintf(lon, sizeof lon, "%.4f", t ? atof(t) : 0.0);
	mt_str(mt_key(p, "name"), name, sizeof name);
	mt_str(mt_key(p, "country"), country, sizeof country);
	mt_str(mt_key(p, "admin1"), region, sizeof region);

	snprintf(url, sizeof url, "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
		"&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day"
		"&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=6",
		lat, lon);
	if (mt_get(c, url))
		return mt_fail(out, "Previsioni non ricevute");
	cur = strstr(mt_buf, "\"current\":{");
	day = strstr(mt_buf, "\"daily\":{");
	if (cur == NULL || day == NULL || mt_key(cur, "temperature_2m") == NULL)
		return mt_fail(out, "Risposta non capita");

	snprintf(tmp, sizeof tmp, "%s~", out);
	f = fopen(tmp, "w");
	if (f == NULL)
		return 1;
	fprintf(f, "OK\n%s\n%s%s%s\n", name[0] ? name : city, region, region[0] && country[0] ? ", " : "", country);
	fprintf(f, "T %d %d %d %d %d %d\n", mt_x10(mt_key(cur, "temperature_2m")), mt_x10(mt_key(cur, "apparent_temperature")),
		mt_x10(mt_key(cur, "relative_humidity_2m")) / 10, mt_x10(mt_key(cur, "wind_speed_10m")),
		mt_x10(mt_key(cur, "weather_code")) / 10, mt_x10(mt_key(cur, "is_day")) / 10);
	for (i = 0; i < 6; i++) {
		char d[16];
		t = mt_item(mt_key(day, "time"), i);
		if (t == NULL)
			break;
		mt_str(t, d, sizeof d);
		fprintf(f, "D %s %d %d %d %d\n", d, mt_x10(mt_item(mt_key(day, "weather_code"), i)) / 10,
			mt_x10(mt_item(mt_key(day, "temperature_2m_max"), i)), mt_x10(mt_item(mt_key(day, "temperature_2m_min"), i)),
			mt_x10(mt_item(mt_key(day, "precipitation_probability_max"), i)) / 10);
	}
	fclose(f);
	return rename(tmp, out) ? 1 : 0;
}

int motore(int argc, char **argv)
{
	if (argc != 4) /* proxy, "citta", nome, uscita */
		return 2;
	ipad_wait_net();
	return meteo_main(argv[0], argv[3], argv[2]);
}
