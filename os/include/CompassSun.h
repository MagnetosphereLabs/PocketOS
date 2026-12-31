// U.S. Naval Observatory, https://aa.usno.navy.mil/faq/sun_approx and /faq/alt_az.
#pragma once
#include <cmath>
#include <cstdint>

namespace bearing::solar {
constexpr double radians=0.01745329251994329577;
struct Sun { double azimuth; double elevation; };
inline double wrap(double a) {
  const double t=std::fmod(a,360.);
  return t<0. ? t+360. : t;
}
inline Sun position(int64_t utc, double lat, double lon) {

  const double d=(double(utc)-946728000.)/86400.;
  const double g=wrap(357.529+.98560028*d)*radians;
  const double q=wrap(280.459+.98564736*d);
  const double l=(q+1.915*std::sin(g)+.020*std::sin(2.*g))*radians;
  const double e=(23.439-.00000036*d)*radians;
  const double ra=std::atan2(std::cos(e)*std::sin(l),std::cos(l));
  const double sd=std::sin(e)*std::sin(l);
  const double cd=std::sqrt(1.-sd*sd);

  const double h=((utc%86400)/240. - 180. + lon + q)*radians-ra;
  const double s=std::sin(lat*radians), c=std::cos(lat*radians);
  const double east=-cd*std::sin(h), meridian=cd*std::cos(h);
  const double north=c*sd-s*meridian, up=s*sd+c*meridian;
  return {wrap(std::atan2(east,north)/radians),
          std::atan2(up,std::sqrt(east*east+north*north))/radians};
}
inline double shadow(Sun sun){return wrap(sun.azimuth+180.);}
}
