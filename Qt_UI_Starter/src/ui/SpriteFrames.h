#pragma once
#include <QtWidgets>

// Remove only the white area connected to the image edges; retain the cream
// inside the character and the white highlights in its eyes.
inline QVector<QPixmap> spriteFrames(const QString& path,int columns=4,int rows=2) {
 QImage sheet(path);
 QVector<QPixmap> frames;
 if(sheet.isNull()) return frames;
 const int w=sheet.width()/columns, h=sheet.height()/rows;
 for(int i=0;i<columns*rows;++i) {
  QImage img=sheet.copy((i%columns)*w,(i/columns)*h,w,h).convertToFormat(QImage::Format_ARGB32);
  QVector<int> queue; queue.reserve(w*h);
  auto add=[&](int x,int y){
   if(x<0||y<0||x>=w||y>=h)return;
   const QRgb c=img.pixel(x,y);
   if(qAlpha(c)==0||qRed(c)<245||qGreen(c)<245||qBlue(c)<245)return;
   img.setPixel(x,y,qRgba(0,0,0,0));queue.append(y*w+x);
  };
  for(int x=0;x<w;++x){add(x,0);add(x,h-1);}
  for(int y=0;y<h;++y){add(0,y);add(w-1,y);}
  for(int k=0;k<queue.size();++k){int x=queue[k]%w,y=queue[k]/w;add(x-1,y);add(x+1,y);add(x,y-1);add(x,y+1);}
  frames.append(QPixmap::fromImage(img));
 }
 return frames;
}
