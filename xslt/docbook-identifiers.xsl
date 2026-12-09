<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:db="http://docbook.org/ns/docbook" xmlns:xlink="http://www.w3.org/1999/xlink"
  xmlns:xs="http://www.w3.org/2001/XMLSchema" exclude-result-prefixes="#all">
  <xsl:output method="xml"/>
  <xsl:mode name="restore" on-no-match="shallow-copy"/>
  <xsl:param name="publication-uri" as="xs:string" required="yes"/>
  <xsl:variable name="publication" select="doc($publication-uri)/Pandoc"/>
  <xsl:variable name="figures" select="$publication/blocks//Figure"/>
  <xsl:key name="identifier" match="db:*[@xml:id]" use="@xml:id"/>

  <xsl:template match="/">
    <xsl:if test="not($publication) or not(db:article)">
      <xsl:message terminate="yes">Expected a Pandoc publication and a DocBook article.</xsl:message>
    </xsl:if>
    <xsl:if test="count($figures) ne count(.//db:figure | .//db:informalfigure)">
      <xsl:message terminate="yes">DocBook conversion changed the number of figures.</xsl:message>
    </xsl:if>
    <xsl:variable name="restored" as="document-node()">
      <xsl:document><xsl:apply-templates select="*" mode="restore"/></xsl:document>
    </xsl:variable>
    <xsl:for-each-group select="$restored//db:*[@xml:id]" group-by="@xml:id">
      <xsl:if test="not(matches(current-grouping-key(), '^\i\c*$')) or contains(current-grouping-key(), ':')">
        <xsl:message terminate="yes">Invalid DocBook ID <xsl:value-of select="current-grouping-key()"/>.</xsl:message>
      </xsl:if>
      <xsl:if test="count(current-group()) ne 1">
        <xsl:message terminate="yes">Duplicate DocBook ID <xsl:value-of select="current-grouping-key()"/>.</xsl:message>
      </xsl:if>
    </xsl:for-each-group>
    <xsl:for-each select="$restored//db:*/(@linkend, @xlink:href[starts-with(., '#')])">
      <xsl:variable name="target" select="if (self::attribute(linkend)) then string(.) else substring(., 2)"/>
      <xsl:if test="not(key('identifier', $target, $restored))">
        <xsl:message terminate="yes">Unresolved DocBook reference #<xsl:value-of select="$target"/>.</xsl:message>
      </xsl:if>
    </xsl:for-each>
    <xsl:sequence select="$restored"/>
  </xsl:template>

  <!-- Pandoc preserves figure order and content but its DocBook writer drops Figure IDs. -->
  <xsl:template match="db:figure | db:informalfigure" mode="restore" priority="2">
    <xsl:variable name="number" as="xs:integer">
      <xsl:number level="any" count="db:figure | db:informalfigure"/>
    </xsl:variable>
    <xsl:variable name="source" select="$figures[$number]"/>
    <xsl:if test="not(deep-equal(.//db:imagedata/@fileref ! string(.), $source//Image/@src ! string(.)))
      or normalize-space(db:title) ne normalize-space($source/Caption)">
      <xsl:message terminate="yes">DocBook figure <xsl:value-of select="$number"/> does not match its source.</xsl:message>
    </xsl:if>
    <xsl:variable name="id" select="($source/@id, @xml:id, @id)[1]"/>
    <xsl:if test="$id and (@xml:id, @id) != $id">
      <xsl:message terminate="yes">Conflicting DocBook figure ID for <xsl:value-of select="$id"/>.</xsl:message>
    </xsl:if>
    <xsl:copy>
      <xsl:if test="$id"><xsl:attribute name="xml:id" select="$id"/></xsl:if>
      <xsl:apply-templates select="(@* except (@xml:id, @id)), node()" mode="#current"/>
    </xsl:copy>
  </xsl:template>

  <!-- Some Pandoc DocBook 5 attributes are still emitted as unqualified IDs. -->
  <xsl:template match="db:*[@id]" mode="restore">
    <xsl:if test="@xml:id and @xml:id ne @id">
      <xsl:message terminate="yes">Conflicting DocBook ID <xsl:value-of select="@id"/>.</xsl:message>
    </xsl:if>
    <xsl:copy>
      <xsl:attribute name="xml:id" select="@id"/>
      <xsl:apply-templates select="(@* except (@xml:id, @id)), node()" mode="#current"/>
    </xsl:copy>
  </xsl:template>
</xsl:stylesheet>
